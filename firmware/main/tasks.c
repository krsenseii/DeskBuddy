/*
 * tasks.c - Gestión de tareas y cálculo de recordatorios.
 */
#include "tasks.h"
#include "storage.h"
#include "events.h"

#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

static const char *TAG = "tasks";

#define TASKS_BLOB_VERSION 1

typedef struct {
    uint32_t version;
    uint16_t next_id;
    uint16_t count;
    task_t items[TASKS_MAX];
} tasks_blob_t;

static tasks_blob_t s_db;
static SemaphoreHandle_t s_lock;

static void lock(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_lock);
}

static void save_locked(void)
{
    storage_set_blob("tasks", &s_db, sizeof(s_db));
}

void tasks_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (!storage_get_blob("tasks", &s_db, sizeof(s_db)) || s_db.version != TASKS_BLOB_VERSION ||
        s_db.count > TASKS_MAX) {
        memset(&s_db, 0, sizeof(s_db));
        s_db.version = TASKS_BLOB_VERSION;
        s_db.next_id = 1;
    }
    for (int i = 0; i < s_db.count; i++) {
        s_db.items[i].title[TASK_TITLE_LEN - 1] = 0;
    }
    ESP_LOGI(TAG, "%d tareas cargadas", s_db.count);
}

static int find_locked(uint16_t id)
{
    for (int i = 0; i < s_db.count; i++) {
        if (s_db.items[i].id == id) {
            return i;
        }
    }
    return -1;
}

int tasks_list(task_t *out, int max)
{
    lock();
    int n = s_db.count < max ? s_db.count : max;
    memcpy(out, s_db.items, n * sizeof(task_t));
    unlock();
    return n;
}

bool tasks_get(uint16_t id, task_t *out)
{
    lock();
    int i = find_locked(id);
    if (i >= 0) {
        *out = s_db.items[i];
    }
    unlock();
    return i >= 0;
}

int tasks_add(const task_t *t)
{
    lock();
    if (s_db.count >= TASKS_MAX) {
        unlock();
        return -1;
    }
    task_t *n = &s_db.items[s_db.count++];
    *n = *t;
    n->id = s_db.next_id++;
    if (s_db.next_id == 0) {
        s_db.next_id = 1;
    }
    n->title[TASK_TITLE_LEN - 1] = 0;
    n->flags &= (uint8_t)~TASKF_PENDING;
    n->last_fired = time(NULL); /* no avisar de ocurrencias pasadas */
    n->snooze_until = 0;
    int id = n->id;
    save_locked();
    unlock();
    ESP_LOGI(TAG, "Tarea %d creada: %s", id, t->title);
    return id;
}

bool tasks_update(uint16_t id, const task_t *t)
{
    lock();
    int i = find_locked(id);
    if (i < 0) {
        unlock();
        return false;
    }
    task_t *cur = &s_db.items[i];
    bool schedule_changed = cur->type != t->type || cur->days != t->days || cur->hour != t->hour ||
                            cur->minute != t->minute || cur->year != t->year ||
                            cur->month != t->month || cur->day != t->day;
    uint8_t pending = cur->flags & TASKF_PENDING;
    int64_t last = cur->last_fired;
    int64_t snooze = cur->snooze_until;
    *cur = *t;
    cur->id = id;
    cur->title[TASK_TITLE_LEN - 1] = 0;
    if (schedule_changed) {
        cur->last_fired = time(NULL);
        cur->snooze_until = 0;
        cur->flags &= (uint8_t)~TASKF_PENDING;
    } else {
        cur->last_fired = last;
        cur->snooze_until = snooze;
        cur->flags = (uint8_t)((cur->flags & ~TASKF_PENDING) | pending);
    }
    if (cur->flags & TASKF_DONE) {
        cur->flags &= (uint8_t)~TASKF_PENDING;
    }
    save_locked();
    unlock();
    return true;
}

bool tasks_delete(uint16_t id)
{
    lock();
    int i = find_locked(id);
    if (i < 0) {
        unlock();
        return false;
    }
    memmove(&s_db.items[i], &s_db.items[i + 1], (s_db.count - i - 1) * sizeof(task_t));
    s_db.count--;
    save_locked();
    unlock();
    return true;
}

bool tasks_complete(uint16_t id)
{
    lock();
    int i = find_locked(id);
    if (i < 0) {
        unlock();
        return false;
    }
    task_t *t = &s_db.items[i];
    t->flags &= (uint8_t)~TASKF_PENDING;
    t->snooze_until = 0;
    if (t->type == TASK_TODO || t->type == TASK_ONCE) {
        t->flags |= TASKF_DONE;
    } else {
        /* Tarea repetitiva: se considera hecha la ocurrencia actual o la siguiente si
         * se completa antes de tiempo (por ejemplo desde la lista). */
        time_t now = time(NULL);
        time_t nxt = tasks_next_occurrence(t, t->last_fired);
        if (nxt != (time_t)-1 && nxt - now < 12 * 3600) {
            t->last_fired = nxt;
        }
    }
    save_locked();
    unlock();
    return true;
}

bool tasks_snooze(uint16_t id, int minutes)
{
    lock();
    int i = find_locked(id);
    if (i < 0) {
        unlock();
        return false;
    }
    task_t *t = &s_db.items[i];
    t->flags &= (uint8_t)~TASKF_PENDING;
    t->snooze_until = time(NULL) + minutes * 60;
    save_locked();
    unlock();
    return true;
}

/* Crea un instante en hora local. mktime normaliza días fuera de rango
 * (por ejemplo 32 de enero -> 1 de febrero) y aplica el horario de verano. */
static time_t make_local(int y, int mo, int d, int h, int mi)
{
    struct tm tm = {0};
    tm.tm_year = y - 1900;
    tm.tm_mon = mo - 1;
    tm.tm_mday = d;
    tm.tm_hour = h;
    tm.tm_min = mi;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

time_t tasks_next_occurrence(const task_t *t, time_t after)
{
    switch (t->type) {
    case TASK_ONCE: {
        time_t v = make_local(t->year, t->month, t->day, t->hour, t->minute);
        return v > after ? v : (time_t)-1;
    }
    case TASK_DAILY:
    case TASK_WEEKLY: {
        if (t->type == TASK_WEEKLY && (t->days & 0x7F) == 0) {
            return (time_t)-1;
        }
        struct tm a;
        localtime_r(&after, &a);
        for (int k = 0; k <= 8; k++) {
            time_t c = make_local(a.tm_year + 1900, a.tm_mon + 1, a.tm_mday + k, t->hour, t->minute);
            if (c <= after) {
                continue;
            }
            if (t->type == TASK_WEEKLY) {
                struct tm ct;
                localtime_r(&c, &ct);
                int bit = (ct.tm_wday + 6) % 7; /* lunes = 0 */
                if (!(t->days & (1 << bit))) {
                    continue;
                }
            }
            return c;
        }
        return (time_t)-1;
    }
    default:
        return (time_t)-1;
    }
}

void tasks_check(time_t now)
{
    int fired[TASKS_MAX];
    int nfired = 0;
    bool changed = false;

    lock();
    for (int i = 0; i < s_db.count; i++) {
        task_t *t = &s_db.items[i];
        if ((t->flags & TASKF_DONE) || !(t->flags & TASKF_REMIND)) {
            continue;
        }
        bool fire = false;

        if (t->snooze_until && now >= t->snooze_until) {
            t->snooze_until = 0;
            fire = true;
        }

        time_t occ = tasks_next_occurrence(t, (time_t)t->last_fired);
        if (occ != (time_t)-1 && occ <= now) {
            /* Si Desk Buddy estuvo apagado, saltamos a la última ocurrencia pasada
             * para avisar una sola vez y no veinte. */
            for (int guard = 0; guard < 400; guard++) {
                time_t n2 = tasks_next_occurrence(t, occ);
                if (n2 == (time_t)-1 || n2 > now) {
                    break;
                }
                occ = n2;
            }
            t->last_fired = occ;
            fire = true;
        }

        if (fire) {
            t->flags |= TASKF_PENDING;
            changed = true;
            fired[nfired++] = t->id;
        }
    }
    if (changed) {
        save_locked();
    }
    unlock();

    for (int i = 0; i < nfired; i++) {
        ESP_LOGI(TAG, "¡Recordatorio! tarea %d", fired[i]);
        ui_post(EV_TASK_DUE, fired[i], 0, 0);
    }
}

int tasks_first_pending(int *count)
{
    int first = -1, n = 0;
    lock();
    for (int i = 0; i < s_db.count; i++) {
        if (s_db.items[i].flags & TASKF_PENDING) {
            if (first < 0) {
                first = s_db.items[i].id;
            }
            n++;
        }
    }
    unlock();
    if (count) {
        *count = n;
    }
    return first;
}

static int agenda_cmp(const void *pa, const void *pb)
{
    const agenda_item_t *a = pa, *b = pb;
    if (a->pending != b->pending) {
        return a->pending ? -1 : 1;
    }
    if ((a->when == -1) != (b->when == -1)) {
        return a->when == -1 ? 1 : -1;
    }
    if (a->when < b->when) {
        return -1;
    }
    if (a->when > b->when) {
        return 1;
    }
    return (int)a->id - (int)b->id;
}

int tasks_agenda(agenda_item_t *out, int max, time_t now)
{
    int n = 0;
    lock();
    for (int i = 0; i < s_db.count && n < max; i++) {
        const task_t *t = &s_db.items[i];
        if (t->flags & TASKF_DONE) {
            continue;
        }
        agenda_item_t *a = &out[n];
        a->id = t->id;
        a->pending = (t->flags & TASKF_PENDING) != 0;
        if (t->type == TASK_TODO) {
            a->when = -1;
        } else if (a->pending) {
            a->when = (time_t)t->last_fired;
        } else {
            time_t from = (time_t)t->last_fired > now ? (time_t)t->last_fired : now;
            a->when = tasks_next_occurrence(t, from);
            if (a->when == (time_t)-1 && t->type == TASK_ONCE) {
                /* fecha pasada sin avisar (p. ej. sin recordatorio): se muestra igualmente */
                a->when = make_local(t->year, t->month, t->day, t->hour, t->minute);
            }
            if (t->snooze_until) {
                a->when = (time_t)t->snooze_until;
            }
        }
        strncpy(a->title, t->title, TASK_TITLE_LEN);
        a->title[TASK_TITLE_LEN - 1] = 0;
        n++;
    }
    unlock();
    qsort(out, n, sizeof(agenda_item_t), agenda_cmp);
    return n;
}
