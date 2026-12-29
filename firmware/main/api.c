/*
 * api.c - Servidor HTTP con la API para la app.
 *
 * Seguridad: cualquier petición (salvo /api/info y /api/pair) necesita la
 * cabecera "Authorization: Bearer <token>". El token se consigue emparejando:
 * la app pide un PIN, Desk Buddy lo muestra en su pantalla y la persona lo
 * escribe en la app. Así nadie más de la WiFi puede manejarlo sin verlo.
 */
#include "api.h"
#include "board.h"
#include "settings.h"
#include "storage.h"
#include "tasks.h"
#include "pomodoro.h"
#include "clock_mgr.h"
#include "weather.h"
#include "wifi_mgr.h"
#include "events.h"
#include "ui.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "mdns.h"
#include "cJSON.h"

static const char *TAG = "api";

#define BODY_MAX        2048
#define PIN_VALID_US    (120LL * 1000000LL)
#define PIN_MAX_TRIES   5

static httpd_handle_t s_server;
static char s_token[33];
static uint32_t s_pin;            /* 0 = no hay PIN activo */
static int64_t s_pin_expires;
static int s_pin_tries;

/* ------------------------------------------------------------------ */
/* Utilidades                                                          */
/* ------------------------------------------------------------------ */

static esp_err_t send_json(httpd_req_t *req, cJSON *obj)
{
    char *s = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t r = httpd_resp_sendstr(req, s ? s : "{}");
    free(s);
    return r;
}

static esp_err_t send_ok(httpd_req_t *req)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    return send_json(req, o);
}

static esp_err_t send_error(httpd_req_t *req, const char *status, const char *msg)
{
    httpd_resp_set_status(req, status);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", false);
    cJSON_AddStringToObject(o, "error", msg);
    return send_json(req, o);
}

/* Lee el cuerpo y lo interpreta como JSON (NULL si no hay o no es válido). */
static cJSON *read_json(httpd_req_t *req)
{
    int len = req->content_len;
    if (len <= 0 || len > BODY_MAX) {
        return NULL;
    }
    char *buf = malloc(len + 1);
    if (!buf) {
        return NULL;
    }
    int got = 0;
    while (got < len) {
        int r = httpd_req_recv(req, buf + got, len - got);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0) {
            free(buf);
            return NULL;
        }
        got += r;
    }
    buf[got] = 0;
    cJSON *j = cJSON_Parse(buf);
    free(buf);
    return j;
}

static bool authorized(httpd_req_t *req)
{
    char hdr[64];
    if (!s_token[0] || httpd_req_get_hdr_value_str(req, "Authorization", hdr, sizeof(hdr)) != ESP_OK) {
        return false;
    }
    if (strncmp(hdr, "Bearer ", 7) != 0) {
        return false;
    }
    const char *t = hdr + 7;
    if (strlen(t) != strlen(s_token)) {
        return false;
    }
    /* comparación en tiempo constante */
    uint8_t diff = 0;
    for (size_t i = 0; s_token[i]; i++) {
        diff |= (uint8_t)(t[i] ^ s_token[i]);
    }
    return diff == 0;
}

#define REQUIRE_AUTH(req)                                                     \
    do {                                                                      \
        if (!authorized(req)) {                                               \
            return send_error(req, "401 Unauthorized", "not_paired");         \
        }                                                                     \
    } while (0)

static bool json_get_int(const cJSON *o, const char *key, int *out)
{
    const cJSON *v = cJSON_GetObjectItem(o, key);
    if (cJSON_IsNumber(v)) {
        *out = v->valueint;
        return true;
    }
    return false;
}

static bool json_get_bool(const cJSON *o, const char *key, bool *out)
{
    const cJSON *v = cJSON_GetObjectItem(o, key);
    if (cJSON_IsBool(v)) {
        *out = cJSON_IsTrue(v);
        return true;
    }
    return false;
}

static bool json_get_str(const cJSON *o, const char *key, char *out, size_t len)
{
    const cJSON *v = cJSON_GetObjectItem(o, key);
    if (cJSON_IsString(v)) {
        snprintf(out, len, "%s", v->valuestring);
        return true;
    }
    return false;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static void delayed_restart_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(1200));
    esp_restart();
}

/* ------------------------------------------------------------------ */
/* Emparejamiento                                                      */
/* ------------------------------------------------------------------ */

static void ensure_token(void)
{
    if (storage_get_str("token", s_token, sizeof(s_token)) && strlen(s_token) == 32) {
        return;
    }
    for (int i = 0; i < 16; i++) {
        uint8_t b = (uint8_t)esp_random();
        snprintf(s_token + i * 2, 3, "%02x", b);
    }
    storage_set_str("token", s_token);
}

static esp_err_t h_info(httpd_req_t *req)
{
    settings_t st;
    settings_get(&st);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "name", st.name);
    cJSON_AddStringToObject(o, "id", wifi_mgr_hostname());
    cJSON_AddStringToObject(o, "fw", DESKBUDDY_FW_VERSION);
    cJSON_AddBoolToObject(o, "authorized", authorized(req));
    return send_json(req, o);
}

static esp_err_t h_pair(httpd_req_t *req)
{
    cJSON *in = read_json(req);
    char pin_str[12] = "";
    bool has_pin = in && json_get_str(in, "pin", pin_str, sizeof(pin_str));
    cJSON_Delete(in);
    int64_t now = esp_timer_get_time();

    if (!has_pin) {
        /* Paso 1: generar PIN y mostrarlo en la pantalla */
        s_pin = 100000 + esp_random() % 900000;
        s_pin_expires = now + PIN_VALID_US;
        s_pin_tries = 0;
        ui_post(EV_PAIR_PIN, (int32_t)s_pin, 0, 0);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddBoolToObject(o, "ok", true);
        cJSON_AddNumberToObject(o, "expires_in", PIN_VALID_US / 1000000);
        return send_json(req, o);
    }

    /* Paso 2: comprobar el PIN escrito en la app */
    if (!s_pin || now > s_pin_expires) {
        s_pin = 0;
        ui_post(EV_PAIR_PIN, 0, 0, 0);
        return send_error(req, "410 Gone", "pin_expired");
    }
    if ((uint32_t)strtoul(pin_str, NULL, 10) != s_pin) {
        if (++s_pin_tries >= PIN_MAX_TRIES) {
            s_pin = 0;
            ui_post(EV_PAIR_PIN, 0, 0, 0);
            return send_error(req, "429 Too Many Requests", "too_many_attempts");
        }
        return send_error(req, "403 Forbidden", "wrong_pin");
    }
    s_pin = 0;
    ensure_token();
    ui_post(EV_PAIR_DONE, 0, 0, 0);
    ESP_LOGI(TAG, "Nueva app emparejada");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON_AddStringToObject(o, "token", s_token);
    return send_json(req, o);
}

static esp_err_t h_unpair(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    /* Cambia el token: todos los móviles tendrán que volver a emparejarse */
    storage_erase("token");
    s_token[0] = 0;
    ensure_token();
    return send_ok(req);
}

/* ------------------------------------------------------------------ */
/* Estado                                                              */
/* ------------------------------------------------------------------ */

static const char *pomo_state_name(pomo_state_t s)
{
    switch (s) {
    case POMO_RUNNING:
        return "running";
    case POMO_PAUSED:
        return "paused";
    case POMO_WAITING:
        return "waiting";
    default:
        return "idle";
    }
}

static cJSON *pomodoro_json(void)
{
    pomo_status_t ps;
    pomo_stats_t stats;
    pomodoro_get_status(&ps);
    pomodoro_get_stats(&stats);
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "state", pomo_state_name(ps.state));
    cJSON_AddStringToObject(p, "phase", pomodoro_phase_name(ps.phase));
    cJSON_AddNumberToObject(p, "remaining", ps.remaining_s);
    cJSON_AddNumberToObject(p, "total", ps.total_s);
    cJSON_AddNumberToObject(p, "done_in_cycle", ps.done_in_cycle);
    cJSON_AddNumberToObject(p, "every", ps.every);
    cJSON *s = cJSON_AddObjectToObject(p, "stats");
    cJSON_AddNumberToObject(s, "today", stats.today);
    cJSON_AddNumberToObject(s, "total", stats.total);
    cJSON_AddNumberToObject(s, "focus_minutes", stats.focus_minutes_total);
    int week[7];
    for (int i = 0; i < 7; i++) {
        week[i] = stats.week[i];
    }
    cJSON_AddItemToObject(s, "week", cJSON_CreateIntArray(week, 7));
    return p;
}

static esp_err_t h_state(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    settings_t st;
    settings_get(&st);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "name", st.name);
    cJSON_AddStringToObject(o, "fw", DESKBUDDY_FW_VERSION);
    cJSON_AddNumberToObject(o, "time", (double)clock_now());
    cJSON_AddBoolToObject(o, "time_valid", clock_is_valid());
    cJSON_AddNumberToObject(o, "uptime", (double)(esp_timer_get_time() / 1000000));
    cJSON_AddNumberToObject(o, "free_heap", heap_caps_get_free_size(MALLOC_CAP_DEFAULT));
    cJSON_AddStringToObject(o, "expression", eyes_expr_name(ui_current_expression()));
    cJSON_AddStringToObject(o, "screen", ui_screen_name());
    cJSON_AddBoolToObject(o, "night", ui_is_night());

    char buf[UI_MESSAGE_LEN];
    if (ui_get_message(buf, sizeof(buf))) {
        cJSON_AddStringToObject(o, "message", buf);
    } else {
        cJSON_AddNullToObject(o, "message");
    }

    int pending = 0;
    tasks_first_pending(&pending);
    cJSON_AddNumberToObject(o, "pending_tasks", pending);

    cJSON *w = cJSON_AddObjectToObject(o, "wifi");
    char tmp[40];
    wifi_mgr_sta_ssid(tmp, sizeof(tmp));
    cJSON_AddStringToObject(w, "ssid", tmp);
    wifi_mgr_ip_str(tmp, sizeof(tmp));
    cJSON_AddStringToObject(w, "ip", tmp);
    cJSON_AddNumberToObject(w, "rssi", wifi_mgr_rssi());

    cJSON_AddItemToObject(o, "pomodoro", pomodoro_json());

    weather_t wx;
    weather_get(&wx);
    if (wx.valid) {
        cJSON *x = cJSON_AddObjectToObject(o, "weather");
        cJSON_AddNumberToObject(x, "temp", wx.temp);
        cJSON_AddNumberToObject(x, "tmax", wx.tmax);
        cJSON_AddNumberToObject(x, "tmin", wx.tmin);
        cJSON_AddNumberToObject(x, "code", wx.code);
        cJSON_AddStringToObject(x, "desc", weather_desc(wx.code));
        cJSON_AddNumberToObject(x, "rain_prob", wx.rain_prob);
        cJSON_AddNumberToObject(x, "updated", (double)wx.updated);
    } else {
        cJSON_AddNullToObject(o, "weather");
    }
    return send_json(req, o);
}

/* ------------------------------------------------------------------ */
/* Ajustes                                                             */
/* ------------------------------------------------------------------ */

static cJSON *settings_json(const settings_t *s)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "name", s->name);
    cJSON *p = cJSON_AddObjectToObject(o, "pomodoro");
    cJSON_AddNumberToObject(p, "work", s->pomo_work);
    cJSON_AddNumberToObject(p, "short", s->pomo_short);
    cJSON_AddNumberToObject(p, "long", s->pomo_long);
    cJSON_AddNumberToObject(p, "every", s->pomo_every);
    cJSON_AddBoolToObject(p, "auto_break", s->pomo_auto_break);
    cJSON_AddBoolToObject(p, "auto_work", s->pomo_auto_work);
    cJSON *d = cJSON_AddObjectToObject(o, "display");
    cJSON_AddNumberToObject(d, "brightness", s->brightness);
    cJSON_AddBoolToObject(d, "flip", s->flip);
    cJSON_AddNumberToObject(d, "card_timeout", s->card_timeout_s);
    cJSON_AddBoolToObject(d, "show_seconds", s->show_seconds);
    cJSON *n = cJSON_AddObjectToObject(o, "night");
    cJSON_AddBoolToObject(n, "enabled", s->night_enabled);
    cJSON_AddNumberToObject(n, "start", s->night_start);
    cJSON_AddNumberToObject(n, "end", s->night_end);
    cJSON_AddBoolToObject(n, "screen_off", s->night_screen_off);
    cJSON_AddNumberToObject(o, "liveliness", s->liveliness);
    cJSON *w = cJSON_AddObjectToObject(o, "weather");
    cJSON_AddBoolToObject(w, "enabled", s->weather_enabled);
    cJSON_AddNumberToObject(w, "lat", s->lat);
    cJSON_AddNumberToObject(w, "lon", s->lon);
    cJSON_AddStringToObject(w, "city", s->city);
    cJSON_AddStringToObject(o, "tz", s->tz);
    cJSON *c = cJSON_AddArrayToObject(o, "countdowns");
    for (int i = 0; i < SETTINGS_MAX_COUNTDOWNS; i++) {
        const countdown_t *cd = &s->countdowns[i];
        if (!cd->name[0] || !cd->year) {
            continue;
        }
        cJSON *e = cJSON_CreateObject();
        char date[16];
        snprintf(date, sizeof(date), "%04u-%02u-%02u", cd->year, cd->month, cd->day);
        cJSON_AddStringToObject(e, "name", cd->name);
        cJSON_AddStringToObject(e, "date", date);
        cJSON_AddItemToArray(c, e);
    }
    return o;
}

static bool parse_date(const char *s, int *y, int *m, int *d)
{
    return s && sscanf(s, "%d-%d-%d", y, m, d) == 3 && *y >= 2000 && *y < 2200 && *m >= 1 &&
           *m <= 12 && *d >= 1 && *d <= 31;
}

static esp_err_t h_settings_get(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    settings_t s;
    settings_get(&s);
    return send_json(req, settings_json(&s));
}

static esp_err_t h_settings_put(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    cJSON *in = read_json(req);
    if (!in) {
        return send_error(req, "400 Bad Request", "bad_json");
    }
    settings_t s;
    settings_get(&s);
    float old_lat = s.lat, old_lon = s.lon;
    bool old_wx = s.weather_enabled;
    int v;
    bool b;

    json_get_str(in, "name", s.name, sizeof(s.name));
    const cJSON *p = cJSON_GetObjectItem(in, "pomodoro");
    if (cJSON_IsObject(p)) {
        if (json_get_int(p, "work", &v)) {
            s.pomo_work = clampi(v, 1, 120);
        }
        if (json_get_int(p, "short", &v)) {
            s.pomo_short = clampi(v, 1, 60);
        }
        if (json_get_int(p, "long", &v)) {
            s.pomo_long = clampi(v, 1, 90);
        }
        if (json_get_int(p, "every", &v)) {
            s.pomo_every = clampi(v, 1, 12);
        }
        if (json_get_bool(p, "auto_break", &b)) {
            s.pomo_auto_break = b;
        }
        if (json_get_bool(p, "auto_work", &b)) {
            s.pomo_auto_work = b;
        }
    }
    const cJSON *d = cJSON_GetObjectItem(in, "display");
    if (cJSON_IsObject(d)) {
        if (json_get_int(d, "brightness", &v)) {
            s.brightness = clampi(v, 0, 100);
        }
        if (json_get_bool(d, "flip", &b)) {
            s.flip = b;
        }
        if (json_get_int(d, "card_timeout", &v)) {
            s.card_timeout_s = clampi(v, 3, 120);
        }
        if (json_get_bool(d, "show_seconds", &b)) {
            s.show_seconds = b;
        }
    }
    const cJSON *n = cJSON_GetObjectItem(in, "night");
    if (cJSON_IsObject(n)) {
        if (json_get_bool(n, "enabled", &b)) {
            s.night_enabled = b;
        }
        if (json_get_int(n, "start", &v)) {
            s.night_start = clampi(v, 0, 1439);
        }
        if (json_get_int(n, "end", &v)) {
            s.night_end = clampi(v, 0, 1439);
        }
        if (json_get_bool(n, "screen_off", &b)) {
            s.night_screen_off = b;
        }
    }
    if (json_get_int(in, "liveliness", &v)) {
        s.liveliness = clampi(v, 0, 100);
    }
    const cJSON *w = cJSON_GetObjectItem(in, "weather");
    if (cJSON_IsObject(w)) {
        const cJSON *lat = cJSON_GetObjectItem(w, "lat");
        const cJSON *lon = cJSON_GetObjectItem(w, "lon");
        if (json_get_bool(w, "enabled", &b)) {
            s.weather_enabled = b;
        }
        if (cJSON_IsNumber(lat) && cJSON_IsNumber(lon) && lat->valuedouble >= -90 &&
            lat->valuedouble <= 90 && lon->valuedouble >= -180 && lon->valuedouble <= 180) {
            s.lat = (float)lat->valuedouble;
            s.lon = (float)lon->valuedouble;
        }
        json_get_str(w, "city", s.city, sizeof(s.city));
    }
    json_get_str(in, "tz", s.tz, sizeof(s.tz));
    const cJSON *c = cJSON_GetObjectItem(in, "countdowns");
    if (cJSON_IsArray(c)) {
        memset(s.countdowns, 0, sizeof(s.countdowns));
        int i = 0;
        const cJSON *e;
        cJSON_ArrayForEach(e, c)
        {
            if (i >= SETTINGS_MAX_COUNTDOWNS) {
                break;
            }
            char date[16] = "";
            int y, m, dd;
            countdown_t *cd = &s.countdowns[i];
            if (json_get_str(e, "name", cd->name, sizeof(cd->name)) &&
                json_get_str(e, "date", date, sizeof(date)) && parse_date(date, &y, &m, &dd)) {
                cd->year = y;
                cd->month = m;
                cd->day = dd;
                i++;
            } else {
                memset(cd, 0, sizeof(*cd));
            }
        }
    }
    cJSON_Delete(in);

    settings_set(&s);
    clock_set_tz(s.tz);
    if (s.weather_enabled && (!old_wx || s.lat != old_lat || s.lon != old_lon)) {
        weather_refresh_now();
    }
    ui_post(EV_SETTINGS, 0, 0, 0);
    return send_json(req, settings_json(&s));
}

/* ------------------------------------------------------------------ */
/* Tareas                                                              */
/* ------------------------------------------------------------------ */

static const char *const TASK_TYPES[] = {"todo", "once", "daily", "weekly"};

static cJSON *task_json(const task_t *t)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", t->id);
    cJSON_AddStringToObject(o, "title", t->title);
    cJSON_AddStringToObject(o, "type", TASK_TYPES[t->type < 4 ? t->type : 0]);
    char buf[16];
    if (t->type == TASK_ONCE) {
        snprintf(buf, sizeof(buf), "%04u-%02u-%02u", t->year, t->month, t->day);
        cJSON_AddStringToObject(o, "date", buf);
    }
    if (t->type != TASK_TODO) {
        snprintf(buf, sizeof(buf), "%02u:%02u", t->hour, t->minute);
        cJSON_AddStringToObject(o, "time", buf);
    }
    if (t->type == TASK_WEEKLY) {
        cJSON *days = cJSON_AddArrayToObject(o, "days");
        for (int i = 0; i < 7; i++) {
            if (t->days & (1 << i)) {
                cJSON_AddItemToArray(days, cJSON_CreateNumber(i + 1));
            }
        }
    }
    cJSON_AddBoolToObject(o, "done", (t->flags & TASKF_DONE) != 0);
    cJSON_AddBoolToObject(o, "remind", (t->flags & TASKF_REMIND) != 0);
    cJSON_AddBoolToObject(o, "pending", (t->flags & TASKF_PENDING) != 0);
    time_t now = clock_now();
    time_t from = (time_t)t->last_fired > now ? (time_t)t->last_fired : now;
    time_t next = (t->flags & TASKF_DONE) ? (time_t)-1 : tasks_next_occurrence(t, from);
    if (t->snooze_until) {
        next = (time_t)t->snooze_until;
    }
    if (next != (time_t)-1) {
        cJSON_AddNumberToObject(o, "next", (double)next);
    } else {
        cJSON_AddNullToObject(o, "next");
    }
    return o;
}

/* Rellena 't' con los campos presentes en el JSON. Devuelve mensaje de error o NULL. */
static const char *task_from_json(const cJSON *in, task_t *t)
{
    char buf[TASK_TITLE_LEN];
    if (json_get_str(in, "title", buf, sizeof(buf))) {
        snprintf(t->title, sizeof(t->title), "%s", buf);
    }
    if (json_get_str(in, "type", buf, sizeof(buf))) {
        int found = -1;
        for (int i = 0; i < 4; i++) {
            if (strcmp(buf, TASK_TYPES[i]) == 0) {
                found = i;
            }
        }
        if (found < 0) {
            return "bad_type";
        }
        t->type = found;
    }
    if (json_get_str(in, "date", buf, sizeof(buf))) {
        int y, m, d;
        if (!parse_date(buf, &y, &m, &d)) {
            return "bad_date";
        }
        t->year = y;
        t->month = m;
        t->day = d;
    }
    if (json_get_str(in, "time", buf, sizeof(buf))) {
        int h, mi;
        if (sscanf(buf, "%d:%d", &h, &mi) != 2 || h < 0 || h > 23 || mi < 0 || mi > 59) {
            return "bad_time";
        }
        t->hour = h;
        t->minute = mi;
    }
    const cJSON *days = cJSON_GetObjectItem(in, "days");
    if (cJSON_IsArray(days)) {
        t->days = 0;
        const cJSON *e;
        cJSON_ArrayForEach(e, days)
        {
            if (cJSON_IsNumber(e) && e->valueint >= 1 && e->valueint <= 7) {
                t->days |= 1 << (e->valueint - 1);
            }
        }
    }
    bool b;
    if (json_get_bool(in, "remind", &b)) {
        t->flags = b ? (t->flags | TASKF_REMIND) : (t->flags & ~TASKF_REMIND);
    }
    if (json_get_bool(in, "done", &b)) {
        t->flags = b ? (t->flags | TASKF_DONE) : (t->flags & ~TASKF_DONE);
    }
    if (!t->title[0]) {
        return "missing_title";
    }
    if (t->type == TASK_ONCE && !t->year) {
        return "missing_date";
    }
    if (t->type == TASK_WEEKLY && !t->days) {
        return "missing_days";
    }
    return NULL;
}

static esp_err_t h_tasks_get(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    task_t *list = malloc(sizeof(task_t) * TASKS_MAX);
    if (!list) {
        return send_error(req, "500 Internal Server Error", "no_memory");
    }
    int n = tasks_list(list, TASKS_MAX);
    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        cJSON_AddItemToArray(arr, task_json(&list[i]));
    }
    free(list);
    return send_json(req, arr);
}

static esp_err_t h_tasks_post(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    cJSON *in = read_json(req);
    if (!in) {
        return send_error(req, "400 Bad Request", "bad_json");
    }
    task_t t = {0};
    t.flags = TASKF_REMIND;
    t.type = TASK_TODO;
    const char *err = task_from_json(in, &t);
    cJSON_Delete(in);
    if (err) {
        return send_error(req, "400 Bad Request", err);
    }
    int id = tasks_add(&t);
    if (id < 0) {
        return send_error(req, "507 Insufficient Storage", "too_many_tasks");
    }
    ui_post(EV_TASKS_CHANGED, 0, 0, 0);
    task_t saved;
    tasks_get(id, &saved);
    return send_json(req, task_json(&saved));
}

/* /api/tasks/<id> y /api/tasks/<id>/done|snooze */
static esp_err_t h_task_item(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    const char *p = req->uri + strlen("/api/tasks/");
    char *end;
    long id = strtol(p, &end, 10);
    if (end == p || id <= 0 || id > 65535) {
        return send_error(req, "404 Not Found", "no_task");
    }
    task_t t;
    if (!tasks_get((uint16_t)id, &t)) {
        return send_error(req, "404 Not Found", "no_task");
    }

    if (strncmp(end, "/done", 5) == 0 && req->method == HTTP_POST) {
        tasks_complete((uint16_t)id);
    } else if (strncmp(end, "/snooze", 7) == 0 && req->method == HTTP_POST) {
        cJSON *in = read_json(req);
        int minutes = 10;
        if (in) {
            json_get_int(in, "minutes", &minutes);
            cJSON_Delete(in);
        }
        tasks_snooze((uint16_t)id, clampi(minutes, 1, 24 * 60));
    } else if ((*end == 0 || *end == '?') && req->method == HTTP_PUT) {
        cJSON *in = read_json(req);
        if (!in) {
            return send_error(req, "400 Bad Request", "bad_json");
        }
        const char *err = task_from_json(in, &t);
        cJSON_Delete(in);
        if (err) {
            return send_error(req, "400 Bad Request", err);
        }
        tasks_update((uint16_t)id, &t);
    } else if ((*end == 0 || *end == '?') && req->method == HTTP_DELETE) {
        tasks_delete((uint16_t)id);
        ui_post(EV_TASKS_CHANGED, 0, 0, 0);
        return send_ok(req);
    } else if ((*end == 0 || *end == '?') && req->method == HTTP_GET) {
        return send_json(req, task_json(&t));
    } else {
        return send_error(req, "404 Not Found", "bad_path");
    }
    ui_post(EV_TASKS_CHANGED, 0, 0, 0);
    tasks_get((uint16_t)id, &t);
    return send_json(req, task_json(&t));
}

/* ------------------------------------------------------------------ */
/* Pomodoro, mensajes, expresiones, hora, sistema                      */
/* ------------------------------------------------------------------ */

static esp_err_t h_pomodoro(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    if (req->method == HTTP_GET) {
        return send_json(req, pomodoro_json());
    }
    cJSON *in = read_json(req);
    char action[16] = "";
    if (in) {
        json_get_str(in, "action", action, sizeof(action));
        cJSON_Delete(in);
    }
    if (!strcmp(action, "start")) {
        pomodoro_start();
    } else if (!strcmp(action, "pause")) {
        pomodoro_pause();
    } else if (!strcmp(action, "resume")) {
        pomodoro_resume();
    } else if (!strcmp(action, "toggle")) {
        pomodoro_toggle();
    } else if (!strcmp(action, "stop")) {
        pomodoro_stop();
    } else if (!strcmp(action, "skip")) {
        pomodoro_skip();
    } else if (!strcmp(action, "next")) {
        pomodoro_next();
    } else {
        return send_error(req, "400 Bad Request", "bad_action");
    }
    ui_post(EV_POMO_CHANGED, 0, 0, 0);
    return send_json(req, pomodoro_json());
}

static esp_err_t h_message(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    if (req->method == HTTP_DELETE) {
        ui_set_message(NULL, EYES_NEUTRAL);
        return send_ok(req);
    }
    cJSON *in = read_json(req);
    char text[UI_MESSAGE_LEN] = "";
    char expr[16] = "love";
    if (in) {
        json_get_str(in, "text", text, sizeof(text));
        json_get_str(in, "expression", expr, sizeof(expr));
        cJSON_Delete(in);
    }
    if (!text[0]) {
        return send_error(req, "400 Bad Request", "missing_text");
    }
    ui_set_message(text, eyes_expr_from_name(expr));
    return send_ok(req);
}

static esp_err_t h_expression(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    cJSON *in = read_json(req);
    char expr[16] = "";
    int seconds = 5;
    if (in) {
        json_get_str(in, "expression", expr, sizeof(expr));
        json_get_int(in, "seconds", &seconds);
        cJSON_Delete(in);
    }
    if (!expr[0]) {
        return send_error(req, "400 Bad Request", "missing_expression");
    }
    ui_post(EV_EXPRESSION, eyes_expr_from_name(expr), clampi(seconds, 1, 600) * 1000, 0);
    return send_ok(req);
}

static esp_err_t h_time(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    cJSON *in = read_json(req);
    if (!in) {
        return send_error(req, "400 Bad Request", "bad_json");
    }
    const cJSON *e = cJSON_GetObjectItem(in, "epoch");
    char tz[48] = "";
    bool has_tz = json_get_str(in, "tz", tz, sizeof(tz)) && tz[0];
    if (cJSON_IsNumber(e) && e->valuedouble > 1700000000.0) {
        /* Solo se acepta la hora del móvil si no tenemos SNTP (o va muy desfasada) */
        double diff = e->valuedouble - (double)clock_now();
        if (!clock_is_valid() || diff > 120 || diff < -120) {
            clock_set_epoch((time_t)e->valuedouble);
        }
    }
    if (has_tz) {
        settings_t s;
        settings_get(&s);
        if (strcmp(s.tz, tz) != 0) {
            snprintf(s.tz, sizeof(s.tz), "%s", tz);
            settings_set(&s);
            clock_set_tz(tz);
        }
    }
    cJSON_Delete(in);
    return send_ok(req);
}

static esp_err_t h_identify(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    ui_post(EV_IDENTIFY, 0, 0, 0);
    return send_ok(req);
}

static esp_err_t h_reboot(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    send_ok(req);
    xTaskCreate(delayed_restart_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t h_wifi_forget(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    wifi_mgr_forget();
    send_ok(req);
    xTaskCreate(delayed_restart_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t h_factory_reset(httpd_req_t *req)
{
    REQUIRE_AUTH(req);
    storage_erase_all();
    send_ok(req);
    xTaskCreate(delayed_restart_task, "reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

/* ------------------------------------------------------------------ */

static void start_mdns(void)
{
    if (mdns_init() != ESP_OK) {
        ESP_LOGE(TAG, "mDNS no disponible");
        return;
    }
    settings_t st;
    settings_get(&st);
    mdns_hostname_set(wifi_mgr_hostname());
    mdns_instance_name_set(st.name);
    mdns_txt_item_t txt[] = {
        {"fw", DESKBUDDY_FW_VERSION},
        {"id", wifi_mgr_hostname()},
        {"name", st.name},
    };
    mdns_service_add(st.name, "_deskbuddy", "_tcp", 80, txt, 3);
    mdns_service_add(st.name, "_http", "_tcp", 80, NULL, 0);
    ESP_LOGI(TAG, "mDNS: %s.local", wifi_mgr_hostname());
}

void api_start(void)
{
    if (s_server) {
        return;
    }
    ensure_token();

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 24;
    cfg.max_open_sockets = 6;
    cfg.lru_purge_enable = true;
    cfg.stack_size = 8192;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    if (httpd_start(&s_server, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo arrancar la API");
        s_server = NULL;
        return;
    }

    const httpd_uri_t uris[] = {
        {.uri = "/api/info", .method = HTTP_GET, .handler = h_info},
        {.uri = "/api/pair", .method = HTTP_POST, .handler = h_pair},
        {.uri = "/api/unpair", .method = HTTP_POST, .handler = h_unpair},
        {.uri = "/api/state", .method = HTTP_GET, .handler = h_state},
        {.uri = "/api/settings", .method = HTTP_GET, .handler = h_settings_get},
        {.uri = "/api/settings", .method = HTTP_PUT, .handler = h_settings_put},
        {.uri = "/api/tasks", .method = HTTP_GET, .handler = h_tasks_get},
        {.uri = "/api/tasks", .method = HTTP_POST, .handler = h_tasks_post},
        {.uri = "/api/tasks/*", .method = HTTP_GET, .handler = h_task_item},
        {.uri = "/api/tasks/*", .method = HTTP_PUT, .handler = h_task_item},
        {.uri = "/api/tasks/*", .method = HTTP_POST, .handler = h_task_item},
        {.uri = "/api/tasks/*", .method = HTTP_DELETE, .handler = h_task_item},
        {.uri = "/api/pomodoro", .method = HTTP_GET, .handler = h_pomodoro},
        {.uri = "/api/pomodoro", .method = HTTP_POST, .handler = h_pomodoro},
        {.uri = "/api/message", .method = HTTP_POST, .handler = h_message},
        {.uri = "/api/message", .method = HTTP_DELETE, .handler = h_message},
        {.uri = "/api/expression", .method = HTTP_POST, .handler = h_expression},
        {.uri = "/api/time", .method = HTTP_POST, .handler = h_time},
        {.uri = "/api/identify", .method = HTTP_POST, .handler = h_identify},
        {.uri = "/api/reboot", .method = HTTP_POST, .handler = h_reboot},
        {.uri = "/api/wifi/forget", .method = HTTP_POST, .handler = h_wifi_forget},
        {.uri = "/api/factory_reset", .method = HTTP_POST, .handler = h_factory_reset},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }
    start_mdns();
    ESP_LOGI(TAG, "API lista en el puerto 80");
}
