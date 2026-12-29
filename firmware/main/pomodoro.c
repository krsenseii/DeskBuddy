/*
 * pomodoro.c - Lógica del Pomodoro.
 *
 * El tiempo se mide con esp_timer (microsegundos desde el arranque), que es
 * monotónico: aunque SNTP corrija la hora del reloj, el temporizador no salta.
 */
#include "pomodoro.h"
#include "settings.h"
#include "storage.h"
#include "events.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "pomodoro";

typedef struct {
    uint32_t version;
    pomo_stats_t stats;
    int32_t day_key;     /* número de día (días desde 1970) del contador "today" */
} stats_blob_t;

static SemaphoreHandle_t s_lock;
static pomo_state_t s_state = POMO_IDLE;
static pomo_phase_t s_phase = PHASE_WORK;
static int64_t s_end_us;          /* instante en que termina la fase (si RUNNING) */
static uint32_t s_remaining_ms;   /* tiempo restante (si PAUSED) */
static uint32_t s_total_s;
static uint8_t s_done_in_cycle;
static stats_blob_t s_stats;

static void lock(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

static void unlock(void)
{
    xSemaphoreGive(s_lock);
}

static uint32_t phase_seconds(pomo_phase_t p)
{
    settings_t st;
    settings_get(&st);
    uint32_t min;
    switch (p) {
    case PHASE_SHORT_BREAK:
        min = st.pomo_short;
        break;
    case PHASE_LONG_BREAK:
        min = st.pomo_long;
        break;
    default:
        min = st.pomo_work;
        break;
    }
    if (min == 0) {
        min = 1;
    }
    return min * 60;
}

static void begin_phase_locked(pomo_phase_t p)
{
    s_phase = p;
    s_total_s = phase_seconds(p);
    s_end_us = esp_timer_get_time() + (int64_t)s_total_s * 1000000LL;
    s_state = POMO_RUNNING;
    ESP_LOGI(TAG, "Empieza fase %s (%lu s)", pomodoro_phase_name(p), (unsigned long)s_total_s);
}

void pomodoro_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (!storage_get_blob("pomostats", &s_stats, sizeof(s_stats)) || s_stats.version != 1) {
        memset(&s_stats, 0, sizeof(s_stats));
        s_stats.version = 1;
    }
}

void pomodoro_start(void)
{
    lock();
    s_done_in_cycle = 0;
    begin_phase_locked(PHASE_WORK);
    unlock();
}

void pomodoro_pause(void)
{
    lock();
    if (s_state == POMO_RUNNING) {
        int64_t left = s_end_us - esp_timer_get_time();
        s_remaining_ms = left > 0 ? (uint32_t)(left / 1000) : 0;
        s_state = POMO_PAUSED;
    }
    unlock();
}

void pomodoro_resume(void)
{
    lock();
    if (s_state == POMO_PAUSED) {
        s_end_us = esp_timer_get_time() + (int64_t)s_remaining_ms * 1000LL;
        s_state = POMO_RUNNING;
    }
    unlock();
}

static pomo_phase_t next_phase_locked(void)
{
    if (s_phase != PHASE_WORK) {
        return PHASE_WORK;
    }
    settings_t st;
    settings_get(&st);
    uint8_t every = st.pomo_every ? st.pomo_every : 4;
    return (s_done_in_cycle >= every) ? PHASE_LONG_BREAK : PHASE_SHORT_BREAK;
}

void pomodoro_next(void)
{
    lock();
    if (s_state == POMO_WAITING) {
        if (s_phase == PHASE_LONG_BREAK) {
            s_done_in_cycle = 0;
        }
        begin_phase_locked(next_phase_locked());
    }
    unlock();
}

void pomodoro_toggle(void)
{
    pomo_state_t st;
    lock();
    st = s_state;
    unlock();
    switch (st) {
    case POMO_IDLE:
        pomodoro_start();
        break;
    case POMO_RUNNING:
        pomodoro_pause();
        break;
    case POMO_PAUSED:
        pomodoro_resume();
        break;
    case POMO_WAITING:
        pomodoro_next();
        break;
    }
}

void pomodoro_stop(void)
{
    lock();
    s_state = POMO_IDLE;
    s_phase = PHASE_WORK;
    s_done_in_cycle = 0;
    unlock();
}

static void count_focus_session_locked(void)
{
    s_stats.stats.today++;
    s_stats.stats.week[0]++;
    s_stats.stats.total++;
    s_stats.stats.focus_minutes_total += s_total_s / 60;
    storage_set_blob("pomostats", &s_stats, sizeof(s_stats));
}

/* Termina la fase actual. Devuelve la siguiente fase y si arranca sola. */
static void finish_phase_locked(bool counted, pomo_phase_t *ended, pomo_phase_t *next, bool *autostart)
{
    settings_t st;
    settings_get(&st);
    *ended = s_phase;
    if (s_phase == PHASE_WORK) {
        if (counted) {
            s_done_in_cycle++;
            count_focus_session_locked();
        }
        *autostart = st.pomo_auto_break;
    } else {
        *autostart = st.pomo_auto_work;
    }
    *next = next_phase_locked();
    if (*autostart) {
        if (s_phase == PHASE_LONG_BREAK) {
            s_done_in_cycle = 0;
        }
        begin_phase_locked(*next);
    } else {
        s_state = POMO_WAITING;
    }
}

void pomodoro_skip(void)
{
    lock();
    if (s_state == POMO_RUNNING || s_state == POMO_PAUSED) {
        pomo_phase_t ended, next;
        bool autostart;
        finish_phase_locked(false, &ended, &next, &autostart);
        /* Saltar es una acción del usuario: siempre empieza la siguiente fase */
        if (!autostart) {
            if (s_phase == PHASE_LONG_BREAK) {
                s_done_in_cycle = 0;
            }
            begin_phase_locked(next);
        }
    } else if (s_state == POMO_WAITING) {
        unlock();
        pomodoro_next();
        return;
    }
    unlock();
}

void pomodoro_tick(void)
{
    lock();
    if (s_state == POMO_RUNNING && esp_timer_get_time() >= s_end_us) {
        pomo_phase_t ended, next;
        bool autostart;
        finish_phase_locked(true, &ended, &next, &autostart);
        unlock();
        ui_post(EV_POMO_PHASE_END, ended, next, autostart);
        return;
    }
    unlock();
}

void pomodoro_get_status(pomo_status_t *out)
{
    settings_t st;
    settings_get(&st);
    lock();
    out->state = s_state;
    out->phase = s_phase;
    out->total_s = s_total_s;
    out->done_in_cycle = s_done_in_cycle;
    out->every = st.pomo_every ? st.pomo_every : 4;
    if (s_state == POMO_RUNNING) {
        int64_t left = s_end_us - esp_timer_get_time();
        out->remaining_s = left > 0 ? (uint32_t)((left + 999999) / 1000000) : 0;
    } else if (s_state == POMO_PAUSED) {
        out->remaining_s = (s_remaining_ms + 999) / 1000;
    } else if (s_state == POMO_WAITING) {
        out->remaining_s = 0;
    } else {
        out->total_s = phase_seconds(PHASE_WORK);
        out->remaining_s = out->total_s;
    }
    unlock();
}

void pomodoro_get_stats(pomo_stats_t *out)
{
    lock();
    *out = s_stats.stats;
    unlock();
}

void pomodoro_roll_day(int32_t day_number)
{
    lock();
    if (s_stats.day_key != day_number) {
        int32_t diff = day_number - s_stats.day_key;
        if (s_stats.day_key == 0 || diff < 0 || diff > 6) {
            memset(s_stats.stats.week, 0, sizeof(s_stats.stats.week));
        } else {
            /* desplaza el historial: lo que era "hoy" pasa a ser "ayer"... */
            for (int i = 6; i >= 0; i--) {
                int src = i - diff;
                s_stats.stats.week[i] = src >= 0 ? s_stats.stats.week[src] : 0;
            }
        }
        s_stats.stats.today = 0;
        s_stats.stats.week[0] = 0;
        s_stats.day_key = day_number;
        storage_set_blob("pomostats", &s_stats, sizeof(s_stats));
    }
    unlock();
}

const char *pomodoro_phase_name(pomo_phase_t p)
{
    switch (p) {
    case PHASE_SHORT_BREAK:
        return "short_break";
    case PHASE_LONG_BREAK:
        return "long_break";
    default:
        return "work";
    }
}
