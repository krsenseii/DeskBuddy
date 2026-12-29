/*
 * ui.c - El "cerebro" visible de Desk Buddy.
 *
 * Una única tarea:
 *   1. recoge eventos (toques, avisos, app...) de una cola,
 *   2. decide qué pantalla toca y qué cara pone,
 *   3. dibuja un fotograma (~30 por segundo) y lo envía a la pantalla.
 *
 * Gestos (por pantalla):
 *   OJOS      1 toque: reloj · 2: Pomodoro · 3: tareas · larga: mimos
 *   TARJETAS  1 toque: siguiente tarjeta · larga: ojos
 *   POMODORO  1: pausa/sigue · 2: saltar fase · 3: parar · larga: ojos
 *   TAREAS    1: siguiente · 2: hecha · larga: ojos
 *   AVISO     1: hecho · 2: +10 min · larga: luego
 *   MENSAJE   cualquier toque: leído
 */
#include "ui.h"
#include "events.h"
#include "screens.h"
#include "gfx.h"
#include "sh1106.h"
#include "eyes.h"
#include "touch.h"
#include "settings.h"
#include "storage.h"
#include "clock_mgr.h"
#include "pomodoro.h"
#include "tasks.h"
#include "weather.h"
#include "wifi_mgr.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_log.h"
#include "qrcode.h"

static const char *TAG = "ui";

#define FRAME_MS             33
#define TOAST_MS             2500
#define TASKS_TIMEOUT_MS     30000
#define POMO_IDLE_TIMEOUT_MS 15000
#define NIGHT_WAKE_MS        15000
#define NOTIFY_REMIND_MS     (5 * 60 * 1000)
#define AGENDA_MAX           20

typedef enum {
    SCR_BOOT = 0,
    SCR_EYES,
    SCR_CARDS,
    SCR_POMO,
    SCR_TASKS,
    SCR_NOTIFY,
    SCR_MESSAGE,
    SCR_PAIR,
    SCR_SETUP,
} screen_t;

static const char *const SCREEN_NAMES[] = {"boot", "eyes", "cards", "pomodoro", "tasks",
                                           "notify", "message", "pair", "setup"};

typedef enum { CARD_CLOCK = 0, CARD_WEATHER, CARD_COUNTDOWN, CARD_TODAY, CARD_INFO } card_kind_t;

static QueueHandle_t s_queue;
static SemaphoreHandle_t s_msg_lock;

/* Estado de la interfaz (solo lo toca la tarea de UI, salvo lo indicado) */
static screen_t s_screen = SCR_BOOT;
static uint32_t s_now;               /* ms desde el arranque */
static uint32_t s_screen_since;
static uint32_t s_last_input;
static settings_t s_set;

static int s_card;                   /* índice dentro de la lista de tarjetas */
static card_kind_t s_card_list[8];
static int s_card_arg[8];
static int s_card_count;

static int s_task_idx;
static agenda_item_t s_agenda[AGENDA_MAX];
static int s_agenda_n;

static int s_notify_id = -1;
static uint32_t s_notify_hidden_at;  /* cuándo se apartó el aviso con pulsación larga */
static uint32_t s_flash_until;       /* parpadeo invertido para llamar la atención */

static uint32_t s_pin;
static uint32_t s_pin_until;

static bool s_setup_details;
static uint8_t s_qr[45 * 45];
static int s_qr_size;

static char s_toast[40];
static uint32_t s_toast_until;

/* Mensaje de la app (protegido por s_msg_lock: lo escribe la API) */
static char s_msg[UI_MESSAGE_LEN];
static eyes_expr_t s_msg_expr = EYES_LOVE;
static volatile bool s_msg_new;

static eyes_expr_t s_override = EYES_NEUTRAL; /* expresión pedida desde la app */
static uint32_t s_override_until;
static volatile eyes_expr_t s_current_expr = EYES_NEUTRAL;

static bool s_night;
static bool s_display_on = true;
static uint32_t s_wake_until;        /* despierto un rato aunque sea de noche */
static int s_last_minute = -1;
static uint32_t s_next_quirk;        /* próxima "ocurrencia" de personalidad */
static bool s_greeted_today;

/* ------------------------------------------------------------------ */

void ui_post(ui_event_type_t type, int32_t a, int32_t b, int32_t c)
{
    if (!s_queue) {
        return;
    }
    ui_event_t e = {.type = type, .a = a, .b = b, .c = c};
    xQueueSend(s_queue, &e, 0);
}

void ui_set_message(const char *text, eyes_expr_t expr)
{
    xSemaphoreTake(s_msg_lock, portMAX_DELAY);
    if (text && text[0]) {
        snprintf(s_msg, sizeof(s_msg), "%s", text);
        s_msg_expr = expr;
        storage_set_str("msg", s_msg);
        storage_set_u32("msg_expr", expr);
    } else {
        s_msg[0] = 0;
        storage_erase("msg");
    }
    xSemaphoreGive(s_msg_lock);
    ui_post(EV_MESSAGE, text && text[0] ? 1 : 0, 0, 0);
}

bool ui_get_message(char *out, int len)
{
    xSemaphoreTake(s_msg_lock, portMAX_DELAY);
    bool has = s_msg[0] != 0;
    if (has) {
        snprintf(out, len, "%s", s_msg);
    }
    xSemaphoreGive(s_msg_lock);
    return has;
}

eyes_expr_t ui_current_expression(void)
{
    return s_current_expr;
}

bool ui_is_night(void)
{
    return s_night;
}

const char *ui_screen_name(void)
{
    return SCREEN_NAMES[s_screen];
}

/* ------------------------------------------------------------------ */
/* Utilidades                                                          */
/* ------------------------------------------------------------------ */

static uint32_t rnd(uint32_t n)
{
    return n ? esp_random() % n : 0;
}

static void toast(const char *text)
{
    snprintf(s_toast, sizeof(s_toast), "%s", text);
    s_toast_until = s_now + TOAST_MS;
}

static void go(screen_t s)
{
    if (s != s_screen) {
        ESP_LOGI(TAG, "pantalla: %s", SCREEN_NAMES[s]);
    }
    s_screen = s;
    s_screen_since = s_now;
}

static void apply_display_settings(void)
{
    settings_get(&s_set);
    sh1106_set_flip(s_set.flip);
    int c = s_set.brightness * 255 / 100;
    if (s_night && !(s_now < s_wake_until)) {
        c /= 6;
    }
    if (c < 1) {
        c = 1;
    }
    sh1106_set_contrast((uint8_t)c);
}

static void format_when(time_t when, char *out, int len)
{
    if (when == (time_t)-1) {
        snprintf(out, len, "sin hora");
        return;
    }
    struct tm t, n;
    time_t now = clock_now();
    localtime_r(&when, &t);
    localtime_r(&now, &n);
    int dd = clock_day_number(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday) -
             clock_day_number(n.tm_year + 1900, n.tm_mon + 1, n.tm_mday);
    if (dd == 0) {
        snprintf(out, len, "hoy %02d:%02d", t.tm_hour, t.tm_min);
    } else if (dd == 1) {
        snprintf(out, len, "mañana %02d:%02d", t.tm_hour, t.tm_min);
    } else if (dd == -1) {
        snprintf(out, len, "ayer %02d:%02d", t.tm_hour, t.tm_min);
    } else if (dd > 1 && dd < 7) {
        snprintf(out, len, "%s %02d:%02d", clock_weekday_short(t.tm_wday), t.tm_hour, t.tm_min);
    } else {
        snprintf(out, len, "%d %s %02d:%02d", t.tm_mday, clock_month_short(t.tm_mon), t.tm_hour,
                 t.tm_min);
    }
}

static void refresh_agenda(void)
{
    s_agenda_n = tasks_agenda(s_agenda, AGENDA_MAX, clock_now());
    if (s_task_idx >= s_agenda_n) {
        s_task_idx = 0;
    }
}

static void build_cards(void)
{
    s_card_count = 0;
    s_card_list[s_card_count++] = CARD_CLOCK;
    if (s_set.weather_enabled) {
        s_card_list[s_card_count++] = CARD_WEATHER;
    }
    for (int i = 0; i < SETTINGS_MAX_COUNTDOWNS; i++) {
        if (s_set.countdowns[i].name[0] && s_set.countdowns[i].year) {
            s_card_arg[s_card_count] = i;
            s_card_list[s_card_count++] = CARD_COUNTDOWN;
        }
    }
    s_card_list[s_card_count++] = CARD_TODAY;
    s_card_list[s_card_count++] = CARD_INFO; /* nombre e IP: útil para conectar la app a mano */
}

/* Genera el QR del WiFi del portal ("WIFI:T:WPA;S:...;P:...;;") */
static void qr_capture(esp_qrcode_handle_t q)
{
    int size = esp_qrcode_get_size(q);
    if (size > 45) {
        s_qr_size = 0;
        return;
    }
    s_qr_size = size;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            s_qr[y * size + x] = esp_qrcode_get_module(q, x, y) ? 1 : 0;
        }
    }
}

static void make_setup_qr(void)
{
    char text[96];
    snprintf(text, sizeof(text), "WIFI:T:WPA;S:%s;P:%s;;", wifi_mgr_ap_ssid(), wifi_mgr_ap_pass());
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func = qr_capture;
    cfg.max_qrcode_version = 7;
    cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
    if (esp_qrcode_generate(&cfg, text) != ESP_OK) {
        s_qr_size = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Cara de fondo según el contexto                                     */
/* ------------------------------------------------------------------ */

static eyes_expr_t base_expression(void)
{
    if (s_now < s_override_until) {
        return s_override;
    }
    pomo_status_t ps;
    pomodoro_get_status(&ps);
    if (ps.state == POMO_RUNNING) {
        return ps.phase == PHASE_WORK ? EYES_FOCUSED : EYES_HAPPY;
    }
    if (ps.state == POMO_PAUSED) {
        return EYES_SLEEPY;
    }
    if (ps.state == POMO_WAITING) {
        return EYES_CURIOUS;
    }
    if (s_night && s_now >= s_wake_until) {
        return EYES_ASLEEP;
    }
    switch (s_screen) {
    case SCR_NOTIFY:
        return EYES_EXCITED;
    case SCR_MESSAGE:
        return s_msg_expr;
    case SCR_PAIR:
        return EYES_CURIOUS;
    default:
        break;
    }
    /* Aburrimiento: mucho rato sin que nadie le haga caso -> se adormila */
    uint32_t idle = s_now - s_last_input;
    uint32_t bored_ms = (uint32_t)(10 + (100 - s_set.liveliness) / 4) * 60 * 1000;
    if (s_set.liveliness > 0 && idle > bored_ms) {
        return EYES_SLEEPY;
    }
    return EYES_NEUTRAL;
}

/* Pequeñas "ocurrencias" para que parezca vivo */
static void personality_tick(void)
{
    if (s_screen != SCR_EYES || s_night || s_set.liveliness == 0) {
        return;
    }
    if (s_now < s_next_quirk) {
        return;
    }
    /* más vivo = ocurrencias más frecuentes (entre ~15 s y ~3 min) */
    uint32_t base = 15000 + (uint32_t)(100 - s_set.liveliness) * 1650;
    s_next_quirk = s_now + base + rnd(base);
    if (s_now < s_override_until || eyes_get_expression() != EYES_NEUTRAL) {
        return;
    }
    static const eyes_expr_t quirks[] = {EYES_HAPPY, EYES_CURIOUS, EYES_SUSPICIOUS, EYES_WINK,
                                         EYES_SURPRISED, EYES_HAPPY, EYES_LOVE};
    eyes_expr_t e = quirks[rnd(sizeof(quirks) / sizeof(quirks[0]))];
    eyes_flash_expression(e, 1200 + rnd(1800));
    if (e == EYES_HAPPY || e == EYES_LOVE) {
        eyes_bounce();
    }
}

/* ------------------------------------------------------------------ */
/* Avisos de tareas                                                    */
/* ------------------------------------------------------------------ */

static bool overlay_blocked(void)
{
    return s_screen == SCR_SETUP || s_screen == SCR_PAIR;
}

static void show_notify_if_pending(bool attention)
{
    int count = 0;
    int id = tasks_first_pending(&count);
    if (id < 0) {
        s_notify_id = -1;
        if (s_screen == SCR_NOTIFY) {
            go(SCR_EYES);
        }
        return;
    }
    s_notify_id = id;
    if (overlay_blocked()) {
        return;
    }
    go(SCR_NOTIFY);
    s_notify_hidden_at = 0;
    s_wake_until = s_now + NIGHT_WAKE_MS;
    if (attention) {
        s_flash_until = s_now + 1500;
        eyes_flash_expression(EYES_SURPRISED, 600);
        eyes_bounce();
    }
}

/* ------------------------------------------------------------------ */
/* Gestos                                                              */
/* ------------------------------------------------------------------ */

static void on_touch(touch_gesture_t g)
{
    s_last_input = s_now;
    bool was_asleep = s_night && s_now >= s_wake_until;
    if (s_night) {
        s_wake_until = s_now + NIGHT_WAKE_MS;
    }
    if (!s_display_on) {
        /* pantalla apagada de noche: el primer toque solo la enciende */
        if (g == TOUCH_DOWN) {
            sh1106_set_power(true);
            s_display_on = true;
            apply_display_settings();
            eyes_flash_expression(EYES_SLEEPY, 1500);
        }
        return;
    }
    if (g == TOUCH_DOWN) {
        if (s_screen == SCR_EYES) {
            eyes_look(0, 0, 400);
        }
        if (was_asleep) {
            apply_display_settings();
            eyes_flash_expression(EYES_SLEEPY, 1500);
        }
        return;
    }

    switch (s_screen) {
    case SCR_BOOT:
        break;

    case SCR_EYES:
        if (g == TOUCH_TAP1) {
            build_cards();
            s_card = 0;
            go(SCR_CARDS);
        } else if (g == TOUCH_TAP2) {
            pomo_status_t ps;
            pomodoro_get_status(&ps);
            if (ps.state == POMO_IDLE) {
                pomodoro_start();
                eyes_flash_expression(EYES_EXCITED, 900);
                toast("¡A concentrarse!");
            }
            go(SCR_POMO);
        } else if (g == TOUCH_TAP3) {
            refresh_agenda();
            s_task_idx = 0;
            go(SCR_TASKS);
        } else if (g == TOUCH_LONG) {
            /* mimos */
            eyes_flash_expression(EYES_LOVE, 2500);
            eyes_bounce();
        }
        break;

    case SCR_CARDS:
        if (g == TOUCH_TAP1) {
            s_card++;
            if (s_card >= s_card_count) {
                go(SCR_EYES);
            } else {
                s_screen_since = s_now;
            }
        } else if (g == TOUCH_TAP2) {
            go(SCR_POMO);
        } else if (g == TOUCH_TAP3) {
            refresh_agenda();
            s_task_idx = 0;
            go(SCR_TASKS);
        } else if (g == TOUCH_LONG) {
            if (s_card < s_card_count && s_card_list[s_card] == CARD_INFO && !wifi_mgr_is_connected()) {
                /* ¿Router nuevo? Desde aquí se vuelve a configurar la WiFi sin la app */
                toast("Abriendo modo WiFi...");
                wifi_mgr_request_portal();
            }
            go(SCR_EYES);
        }
        break;

    case SCR_POMO: {
        pomo_status_t ps;
        pomodoro_get_status(&ps);
        if (g == TOUCH_TAP1) {
            pomodoro_toggle();
            pomodoro_get_status(&ps);
            if (ps.state == POMO_PAUSED) {
                toast("En pausa");
            } else if (ps.state == POMO_RUNNING) {
                eyes_bounce();
            }
        } else if (g == TOUCH_TAP2) {
            if (ps.state != POMO_IDLE) {
                pomodoro_skip();
                toast("Fase saltada");
            }
        } else if (g == TOUCH_TAP3) {
            pomodoro_stop();
            toast("Pomodoro parado");
            eyes_flash_expression(EYES_SAD, 1200);
            go(SCR_EYES);
        } else if (g == TOUCH_LONG) {
            go(SCR_EYES);
        }
        break;
    }

    case SCR_TASKS:
        if (g == TOUCH_TAP1) {
            if (s_agenda_n > 0) {
                s_task_idx = (s_task_idx + 1) % s_agenda_n;
            }
            s_screen_since = s_now;
        } else if (g == TOUCH_TAP2) {
            if (s_agenda_n > 0) {
                tasks_complete(s_agenda[s_task_idx].id);
                eyes_flash_expression(EYES_HAPPY, 1500);
                eyes_bounce();
                toast("¡Hecha!");
                refresh_agenda();
            }
            s_screen_since = s_now;
        } else if (g == TOUCH_LONG) {
            go(SCR_EYES);
        }
        break;

    case SCR_NOTIFY:
        if (g == TOUCH_TAP1 && s_notify_id >= 0) {
            tasks_complete((uint16_t)s_notify_id);
            eyes_flash_expression(EYES_HAPPY, 1500);
            eyes_bounce();
            toast("¡Bien hecho!");
            go(SCR_EYES);
            show_notify_if_pending(false);
        } else if (g == TOUCH_TAP2 && s_notify_id >= 0) {
            tasks_snooze((uint16_t)s_notify_id, 10);
            toast("Te aviso en 10 min");
            go(SCR_EYES);
            show_notify_if_pending(false);
        } else if (g == TOUCH_LONG) {
            s_notify_hidden_at = s_now;
            go(SCR_EYES);
        }
        break;

    case SCR_MESSAGE:
        if (g == TOUCH_TAP1 || g == TOUCH_TAP2 || g == TOUCH_TAP3 || g == TOUCH_LONG) {
            ui_set_message(NULL, EYES_NEUTRAL);
            eyes_flash_expression(EYES_LOVE, 2000);
            eyes_bounce();
            go(SCR_EYES);
        }
        break;

    case SCR_PAIR:
        if (g == TOUCH_LONG) {
            s_pin = 0;
            go(SCR_EYES);
        }
        break;

    case SCR_SETUP:
        if (g == TOUCH_TAP1) {
            s_setup_details = !s_setup_details;
        }
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Eventos                                                             */
/* ------------------------------------------------------------------ */

static void handle_event(const ui_event_t *e)
{
    switch (e->type) {
    case EV_TOUCH:
        on_touch((touch_gesture_t)e->a);
        break;

    case EV_TASK_DUE:
        show_notify_if_pending(true);
        break;

    case EV_POMO_PHASE_END: {
        pomo_phase_t ended = (pomo_phase_t)e->a;
        s_wake_until = s_now + NIGHT_WAKE_MS;
        s_flash_until = s_now + 1200;
        if (s_screen != SCR_SETUP && s_screen != SCR_PAIR && s_screen != SCR_NOTIFY) {
            go(SCR_POMO);
        }
        if (ended == PHASE_WORK) {
            eyes_flash_expression(EYES_EXCITED, 3000);
            eyes_bounce();
            toast("¡Sesión completada!");
        } else {
            eyes_flash_expression(EYES_SURPRISED, 1500);
            toast("¡Fin del descanso!");
        }
        break;
    }

    case EV_POMO_CHANGED: {
        pomo_status_t ps;
        pomodoro_get_status(&ps);
        if (ps.state != POMO_IDLE && (s_screen == SCR_EYES || s_screen == SCR_CARDS)) {
            go(SCR_POMO);
        } else if (ps.state == POMO_IDLE && s_screen == SCR_POMO) {
            go(SCR_EYES);
        }
        break;
    }

    case EV_MESSAGE:
        if (e->a) {
            s_msg_new = true;
            s_wake_until = s_now + NIGHT_WAKE_MS;
            if (!overlay_blocked() && s_screen != SCR_NOTIFY) {
                go(SCR_MESSAGE);
                eyes_bounce();
                s_flash_until = s_now + 900;
            }
        } else if (s_screen == SCR_MESSAGE) {
            go(SCR_EYES);
        }
        break;

    case EV_EXPRESSION:
        s_override = (eyes_expr_t)e->a;
        s_override_until = s_now + (uint32_t)e->b;
        s_wake_until = s_now + (uint32_t)e->b;
        eyes_bounce();
        if (s_screen == SCR_CARDS || s_screen == SCR_TASKS) {
            go(SCR_EYES);
        }
        break;

    case EV_PAIR_PIN:
        if (e->a) {
            s_pin = (uint32_t)e->a;
            s_pin_until = s_now + 120000;
            s_wake_until = s_pin_until;
            if (s_screen != SCR_SETUP) {
                go(SCR_PAIR);
            }
        } else {
            s_pin = 0;
            if (s_screen == SCR_PAIR) {
                go(SCR_EYES);
            }
        }
        break;

    case EV_PAIR_DONE:
        s_pin = 0;
        go(SCR_EYES);
        eyes_flash_expression(EYES_LOVE, 2500);
        eyes_bounce();
        toast("¡Emparejado!");
        break;

    case EV_WIFI:
        if (e->a == WIFI_ST_PORTAL) {
            make_setup_qr();
            s_setup_details = false;
            go(SCR_SETUP);
        } else if (e->a == WIFI_ST_CONNECTED) {
            if (s_screen == SCR_BOOT || s_screen == SCR_EYES) {
                toast("WiFi conectado");
            }
        }
        break;

    case EV_SETTINGS:
        apply_display_settings();
        eyes_flash_expression(EYES_HAPPY, 1000);
        if (s_screen == SCR_CARDS) {
            build_cards();
            if (s_card >= s_card_count) {
                s_card = 0;
            }
        }
        break;

    case EV_IDENTIFY:
        s_wake_until = s_now + NIGHT_WAKE_MS;
        s_flash_until = s_now + 2000;
        if (!overlay_blocked()) {
            go(SCR_EYES);
        }
        eyes_flash_expression(EYES_SURPRISED, 2500);
        eyes_bounce();
        toast("¡Aquí estoy!");
        break;

    case EV_TASKS_CHANGED:
        if (s_screen == SCR_TASKS) {
            refresh_agenda();
        }
        if (s_screen == SCR_NOTIFY || s_notify_id >= 0) {
            int c;
            if (tasks_first_pending(&c) < 0) {
                s_notify_id = -1;
                if (s_screen == SCR_NOTIFY) {
                    go(SCR_EYES);
                }
            }
        }
        break;

    case EV_TIME_SYNCED:
        s_last_minute = -1;
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Tareas periódicas (cada segundo)                                    */
/* ------------------------------------------------------------------ */

static bool in_night_window(int minutes)
{
    int a = s_set.night_start, b = s_set.night_end;
    if (a == b) {
        return false;
    }
    if (a < b) {
        return minutes >= a && minutes < b;
    }
    return minutes >= a || minutes < b; /* cruza la medianoche */
}

static void every_second(void)
{
    if (!clock_is_valid()) {
        s_night = false;
        return;
    }
    time_t now = clock_now();
    tasks_check(now);

    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_min != s_last_minute) {
        s_last_minute = t.tm_min;
        pomodoro_roll_day(clock_day_number(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday));
    }

    pomo_status_t ps;
    pomodoro_get_status(&ps);
    bool was_night = s_night;
    s_night = s_set.night_enabled && in_night_window(t.tm_hour * 60 + t.tm_min) &&
              ps.state == POMO_IDLE && s_screen != SCR_SETUP;
    if (s_night != was_night) {
        ESP_LOGI(TAG, "%s", s_night ? "Buenas noches" : "Buenos días");
        apply_display_settings();
        if (s_night) {
            s_greeted_today = false;
            if (s_screen == SCR_CARDS || s_screen == SCR_TASKS || s_screen == SCR_POMO) {
                go(SCR_EYES);
            }
        } else {
            if (!s_display_on) {
                sh1106_set_power(true);
                s_display_on = true;
            }
            if (!s_greeted_today) {
                s_greeted_today = true;
                eyes_flash_expression(EYES_EXCITED, 2500);
                eyes_bounce();
                toast("¡Buenos días!");
            }
        }
    }

    /* Pantalla apagada del todo por la noche (si se ha pedido) */
    bool want_off = s_night && s_set.night_screen_off && s_now >= s_wake_until &&
                    s_screen == SCR_EYES;
    if (want_off && s_display_on) {
        sh1106_set_power(false);
        s_display_on = false;
    } else if (!want_off && !s_display_on) {
        sh1106_set_power(true);
        s_display_on = true;
    }
    /* volver al brillo bajo cuando se acaba el rato despierto */
    static bool was_awake;
    bool awake = s_now < s_wake_until;
    if (s_night && was_awake && !awake) {
        apply_display_settings();
    }
    was_awake = awake;

    /* Recordar avisos apartados cada 5 minutos */
    if (s_notify_id >= 0 && s_screen == SCR_EYES && s_notify_hidden_at &&
        s_now - s_notify_hidden_at > NOTIFY_REMIND_MS) {
        show_notify_if_pending(true);
    }
}

/* ------------------------------------------------------------------ */
/* Dibujo                                                              */
/* ------------------------------------------------------------------ */

static void draw_cards(void)
{
    card_kind_t k = s_card_list[s_card];
    struct tm t;
    clock_local(&t);
    weather_t wx;
    weather_get(&wx);

    switch (k) {
    case CARD_CLOCK: {
        clock_vm_t vm = {
            .time_valid = clock_is_valid(),
            .hour = t.tm_hour,
            .min = t.tm_min,
            .sec = t.tm_sec,
            .show_seconds = s_set.show_seconds,
            .wday = t.tm_wday,
            .mday = t.tm_mday,
            .mon = t.tm_mon,
            .wx_valid = wx.valid && s_set.weather_enabled,
            .temp = (int)(wx.temp + (wx.temp >= 0 ? 0.5f : -0.5f)),
            .wx_kind = weather_kind(wx.code),
            .is_day = wx.is_day,
            .online = wifi_mgr_is_connected(),
        };
        scr_clock(&vm);
        break;
    }
    case CARD_WEATHER: {
        weather_vm_t vm = {
            .enabled = s_set.weather_enabled,
            .valid = wx.valid,
            .temp = (int)(wx.temp + (wx.temp >= 0 ? 0.5f : -0.5f)),
            .tmax = (int)(wx.tmax + 0.5f),
            .tmin = (int)(wx.tmin + (wx.tmin >= 0 ? 0.5f : -0.5f)),
            .wx_kind = weather_kind(wx.code),
            .is_day = wx.is_day,
            .desc = weather_desc(wx.code),
            .rain_prob = wx.rain_prob,
            .city = s_set.city,
        };
        scr_weather(&vm);
        break;
    }
    case CARD_COUNTDOWN: {
        const countdown_t *cd = &s_set.countdowns[s_card_arg[s_card]];
        int today = clock_day_number(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
        countdown_vm_t vm = {
            .name = cd->name,
            .days = clock_day_number(cd->year, cd->month, cd->day) - today,
        };
        scr_countdown(&vm);
        break;
    }
    case CARD_TODAY: {
        pomo_stats_t st;
        pomodoro_get_stats(&st);
        refresh_agenda();
        char when[24] = "";
        const char *title = NULL;
        if (s_agenda_n > 0) {
            title = s_agenda[0].title;
            format_when(s_agenda[0].when, when, sizeof(when));
        }
        today_vm_t vm = {
            .wday = t.tm_wday,
            .mday = t.tm_mday,
            .mon = t.tm_mon,
            .focus_today = st.today,
            .focus_minutes_today = st.today * s_set.pomo_work,
            .pending = s_agenda_n,
            .next_title = title,
            .next_when = when,
        };
        scr_today(&vm);
        break;
    }
    case CARD_INFO: {
        char ip[20] = "", ssid[33] = "";
        bool on = wifi_mgr_is_connected();
        if (on) {
            wifi_mgr_ip_str(ip, sizeof(ip));
            wifi_mgr_sta_ssid(ssid, sizeof(ssid));
        }
        scr_info(s_set.name, on ? ip : NULL, ssid, wifi_mgr_hostname());
        break;
    }
    }
}

static void draw_frame(void)
{
    gfx_clear();
    switch (s_screen) {
    case SCR_BOOT:
        scr_eyes(-1, false, false, s_now);
        break;

    case SCR_EYES: {
        pomo_status_t ps;
        pomodoro_get_status(&ps);
        float prog = -1;
        if (ps.state == POMO_RUNNING || ps.state == POMO_PAUSED) {
            prog = ps.total_s ? 1.0f - (float)ps.remaining_s / ps.total_s : 0;
        }
        bool zzz = s_night && s_now >= s_wake_until;
        scr_eyes(prog, zzz, s_notify_id >= 0, s_now);
        break;
    }

    case SCR_CARDS:
        draw_cards();
        break;

    case SCR_POMO: {
        pomo_status_t ps;
        pomodoro_get_status(&ps);
        pomo_vm_t vm = {
            .state = ps.state,
            .phase = ps.phase,
            .remaining_s = ps.remaining_s,
            .total_s = ps.total_s,
            .done_in_cycle = ps.done_in_cycle,
            .every = ps.every,
            .now_ms = s_now,
        };
        scr_pomodoro(&vm);
        break;
    }

    case SCR_TASKS: {
        struct tm t;
        clock_local(&t);
        char when[24] = "";
        tasks_vm_t vm = {.count = s_agenda_n, .index = s_task_idx, .hour = -1};
        if (clock_is_valid()) {
            vm.hour = t.tm_hour;
            vm.min = t.tm_min;
        }
        if (s_agenda_n > 0) {
            vm.title = s_agenda[s_task_idx].title;
            vm.pending = s_agenda[s_task_idx].pending;
            format_when(s_agenda[s_task_idx].when, when, sizeof(when));
            vm.when = when;
        }
        scr_tasks(&vm);
        break;
    }

    case SCR_NOTIFY: {
        task_t t;
        int count = 0;
        tasks_first_pending(&count);
        if (s_notify_id >= 0 && tasks_get((uint16_t)s_notify_id, &t)) {
            char when[24];
            if (t.type == TASK_TODO) {
                snprintf(when, sizeof(when), "Recordatorio");
            } else {
                snprintf(when, sizeof(when), "%02d:%02d", t.hour, t.minute);
            }
            scr_notify(t.title, when, count - 1, s_now);
        } else {
            scr_notify("Recordatorio", "", 0, s_now);
        }
        break;
    }

    case SCR_MESSAGE: {
        char msg[UI_MESSAGE_LEN];
        if (!ui_get_message(msg, sizeof(msg))) {
            msg[0] = 0;
        }
        scr_message(msg);
        break;
    }

    case SCR_PAIR: {
        int left = s_pin_until > s_now ? (int)((s_pin_until - s_now) / 1000) : 0;
        scr_pin(s_pin, left);
        break;
    }

    case SCR_SETUP:
        scr_setup(wifi_mgr_ap_ssid(), wifi_mgr_ap_pass(), s_setup_details, s_qr, s_qr_size);
        break;
    }

    if (s_now < s_toast_until) {
        scr_toast(s_toast);
    }
    /* parpadeo de atención: invierte la pantalla a ratos */
    if (s_now < s_flash_until && ((s_flash_until - s_now) / 250) % 2 == 1) {
        gfx_fill_rect(0, 0, GFX_W, GFX_H, GFX_INVERT);
    }
}

/* Vuelta automática a los ojos cuando no se toca nada */
static void timeouts(void)
{
    uint32_t since_input = s_now - (s_last_input > s_screen_since ? s_last_input : s_screen_since);
    switch (s_screen) {
    case SCR_BOOT:
        if (s_now > 2200) {
            if (wifi_mgr_state() == WIFI_ST_PORTAL) {
                make_setup_qr();
                go(SCR_SETUP);
            } else {
                char msg[4];
                go(SCR_EYES);
                eyes_flash_expression(EYES_HAPPY, 1500);
                eyes_bounce();
                if (ui_get_message(msg, sizeof(msg))) {
                    go(SCR_MESSAGE);
                }
                show_notify_if_pending(true);
            }
        } else if (s_now > 900 && eyes_get_expression() == EYES_ASLEEP) {
            eyes_set_expression(EYES_NEUTRAL); /* "abre los ojos" */
        }
        break;
    case SCR_CARDS:
        if (since_input > (uint32_t)s_set.card_timeout_s * 1000) {
            go(SCR_EYES);
        }
        break;
    case SCR_TASKS:
        if (since_input > TASKS_TIMEOUT_MS) {
            go(SCR_EYES);
        }
        break;
    case SCR_POMO: {
        pomo_status_t ps;
        pomodoro_get_status(&ps);
        if (ps.state == POMO_IDLE && since_input > POMO_IDLE_TIMEOUT_MS) {
            go(SCR_EYES);
        }
        break;
    }
    case SCR_PAIR:
        if (s_now > s_pin_until) {
            s_pin = 0;
            go(SCR_EYES);
        }
        break;
    default:
        break;
    }
}

static void ui_task(void *arg)
{
    uint32_t last = (uint32_t)(esp_timer_get_time() / 1000);
    uint32_t next_second = 0;
    s_last_input = last;
    s_next_quirk = last + 20000;

    /* arranque: ojos cerrados que se abren */
    eyes_set_expression(EYES_ASLEEP);

    for (;;) {
        ui_event_t e;
        while (xQueueReceive(s_queue, &e, 0) == pdTRUE) {
            s_now = (uint32_t)(esp_timer_get_time() / 1000);
            handle_event(&e);
        }

        s_now = (uint32_t)(esp_timer_get_time() / 1000);
        float dt = (s_now - last) / 1000.0f;
        last = s_now;

        pomodoro_tick();
        if (s_now >= next_second) {
            next_second = s_now + 1000;
            every_second();
        }
        timeouts();
        personality_tick();

        if (s_screen != SCR_BOOT) {
            eyes_expr_t base = base_expression();
            if (eyes_get_expression() != base) {
                eyes_set_expression(base);
            }
        }
        s_current_expr = eyes_get_expression();
        eyes_set_idle(!(s_night && s_now >= s_wake_until));
        eyes_update(s_now, dt);

        if (s_display_on) {
            draw_frame();
            sh1106_flush(gfx_buffer());
        }

        /* esperar al siguiente fotograma, pero despertar antes si llega un evento */
        uint32_t spent = (uint32_t)(esp_timer_get_time() / 1000) - s_now;
        uint32_t wait = spent < FRAME_MS ? FRAME_MS - spent : 1;
        if (!s_display_on) {
            wait = 200; /* de noche con la pantalla apagada no hace falta correr */
        }
        if (xQueuePeek(s_queue, &e, pdMS_TO_TICKS(wait)) == pdTRUE) {
            /* hay evento: se procesa al principio del bucle */
        }
    }
}

void ui_start(void)
{
    s_queue = xQueueCreate(24, sizeof(ui_event_t));
    s_msg_lock = xSemaphoreCreateMutex();

    /* mensaje pendiente de un arranque anterior */
    if (storage_get_str("msg", s_msg, sizeof(s_msg)) && s_msg[0]) {
        uint32_t ex = EYES_LOVE;
        storage_get_u32("msg_expr", &ex);
        s_msg_expr = ex < EYES_EXPR_COUNT ? (eyes_expr_t)ex : EYES_LOVE;
    } else {
        s_msg[0] = 0;
    }

    settings_get(&s_set);
    apply_display_settings();
    xTaskCreate(ui_task, "ui", 6144, NULL, 5, NULL);
}
