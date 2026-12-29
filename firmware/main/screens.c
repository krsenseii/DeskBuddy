/*
 * screens.c - Maquetación de todas las pantallas (128 x 64 píxeles).
 *
 * Coordenadas: (0,0) arriba a la izquierda. La fuente pequeña mide 5x7
 * (6 px de ancho con el espacio). El reloj grande usa dígitos de 7 segmentos.
 */
#include "screens.h"
#include "gfx.h"
#include "eyes.h"
#include "weather.h"

#include <stdio.h>
#include <string.h>

static const char *const WDAY[] = {"dom", "lun", "mar", "mié", "jue", "vie", "sáb"};
static const char *const WDAY_LONG[] = {"Domingo", "Lunes", "Martes", "Miércoles",
                                        "Jueves", "Viernes", "Sábado"};
static const char *const MON[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                  "jul", "ago", "sep", "oct", "nov", "dic"};

/* Ojos pequeños en la parte de arriba (para pantallas con información) */
static void compact_eyes(int y, int h)
{
    eyes_draw(0, y, GFX_W, h);
}

void scr_zzz(int x, int y, uint32_t now_ms)
{
    /* tres "z" que suben y aparecen una tras otra */
    int phase = (now_ms / 600) % 4;
    for (int i = 0; i < 3; i++) {
        if (i >= phase) {
            break;
        }
        int scale = i == 2 ? 2 : 1;
        int yy = y - i * 7 - (i == 2 ? 4 : 0);
        gfx_text(x + i * 7, yy, "z", scale, GFX_WHITE);
    }
}

void scr_eyes(float pomo_progress, bool zzz, bool badge, uint32_t now_ms)
{
    eyes_draw(0, 0, GFX_W, GFX_H);
    if (pomo_progress >= 0.0f) {
        int w = (int)(pomo_progress * GFX_W + 0.5f);
        gfx_hline(0, 63, w, GFX_WHITE);
        /* puntito parpadeante al final de la barra */
        if ((now_ms / 500) & 1) {
            gfx_pixel(w, 62, GFX_WHITE);
        }
    }
    if (zzz) {
        scr_zzz(100, 16, now_ms);
    }
    if (badge) {
        /* campanita: hay un aviso pendiente */
        gfx_fill_circle(121, 5, 4, GFX_WHITE);
        gfx_text(120, 2, "!", 1, GFX_BLACK);
    }
}

/* ------------------------------------------------------------------ */

void scr_clock(const clock_vm_t *vm)
{
    compact_eyes(0, 28);
    char buf[24];
    if (vm->time_valid) {
        snprintf(buf, sizeof(buf), "%02d:%02d", vm->hour, vm->min);
    } else {
        snprintf(buf, sizeof(buf), "--:--");
    }
    int h = 22;
    int w = gfx_big_text_width(h, buf);
    int sec_w = vm->show_seconds ? 14 : 0;
    int x = (GFX_W - w - sec_w) / 2;
    gfx_big_text(x, 31, h, buf, GFX_WHITE);
    if (vm->show_seconds && vm->time_valid) {
        snprintf(buf, sizeof(buf), "%02d", vm->sec);
        gfx_text(x + w + 3, 31 + h - 7, buf, 1, GFX_WHITE);
    }

    /* fila de abajo: fecha a la izquierda, tiempo a la derecha */
    if (vm->time_valid) {
        snprintf(buf, sizeof(buf), "%s %d %s", WDAY[vm->wday % 7], vm->mday, MON[vm->mon % 12]);
    } else {
        snprintf(buf, sizeof(buf), vm->online ? "sincronizando" : "sin hora");
    }
    gfx_text(1, 57, buf, 1, GFX_WHITE);
    if (vm->wx_valid) {
        snprintf(buf, sizeof(buf), "%d°", vm->temp);
        int tw = gfx_text_width(buf, 1);
        gfx_text(GFX_W - tw - 1, 57, buf, 1, GFX_WHITE);
        weather_draw_icon(GFX_W - tw - 14, 54, 11, (wx_kind_t)vm->wx_kind, vm->is_day);
    } else if (!vm->online) {
        /* WiFi caído: pequeña marca discreta */
        gfx_text(GFX_W - 7, 57, "·", 1, GFX_WHITE);
    }
}

void scr_weather(const weather_vm_t *vm)
{
    char buf[32];
    if (!vm->enabled || !vm->valid) {
        compact_eyes(0, 30);
        gfx_text_aligned(0, 36, GFX_W, vm->enabled ? "Mirando el cielo..." : "Tiempo desactivado", 1,
                         GFX_WHITE, GFX_ALIGN_CENTER);
        gfx_text_aligned(0, 50, GFX_W, vm->enabled ? "(necesito WiFi)" : "Actívalo en la app", 1,
                         GFX_WHITE, GFX_ALIGN_CENTER);
        return;
    }
    /* ciudad arriba */
    gfx_text_aligned(0, 0, GFX_W, vm->city && vm->city[0] ? vm->city : "El tiempo", 1, GFX_WHITE,
                     GFX_ALIGN_CENTER);
    weather_draw_icon(4, 14, 36, (wx_kind_t)vm->wx_kind, vm->is_day);

    /* temperatura grande */
    snprintf(buf, sizeof(buf), "%d", vm->temp);
    int h = 22;
    int x = 50;
    int w = gfx_big_text(x, 12, h, buf, GFX_WHITE);
    gfx_circle(x + w + 4, 14, 2, GFX_WHITE);   /* símbolo de grado */
    gfx_text(x + w + 8, 12, "C", 1, GFX_WHITE);

    gfx_text(50, 38, vm->desc ? vm->desc : "", 1, GFX_WHITE);
    snprintf(buf, sizeof(buf), "%d°/%d°", vm->tmax, vm->tmin);
    gfx_text(50, 48, buf, 1, GFX_WHITE);
    if (vm->rain_prob >= 0) {
        snprintf(buf, sizeof(buf), "lluvia %d%%", vm->rain_prob);
        gfx_text(50, 57, buf, 1, GFX_WHITE);
    }
}

void scr_countdown(const countdown_vm_t *vm)
{
    char buf[16];
    gfx_text_aligned(0, 1, GFX_W, vm->name, 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_hline(20, 11, GFX_W - 40, GFX_WHITE);
    if (vm->days == 0) {
        eyes_draw(0, 14, GFX_W, 32);
        gfx_text_aligned(0, 50, GFX_W, "¡Es hoy!", 2, GFX_WHITE, GFX_ALIGN_CENTER);
        return;
    }
    if (vm->days < 0) {
        snprintf(buf, sizeof(buf), "%d", -vm->days);
        int w = gfx_big_text_width(26, buf);
        gfx_big_text((GFX_W - w) / 2, 17, 26, buf, GFX_WHITE);
        gfx_text_aligned(0, 52, GFX_W, -vm->days == 1 ? "día desde entonces" : "días desde entonces", 1,
                         GFX_WHITE, GFX_ALIGN_CENTER);
        return;
    }
    snprintf(buf, sizeof(buf), "%d", vm->days);
    int w = gfx_big_text_width(26, buf);
    gfx_big_text((GFX_W - w) / 2, 17, 26, buf, GFX_WHITE);
    gfx_text_aligned(0, 52, GFX_W, vm->days == 1 ? "¡queda 1 día!" : "días", 1, GFX_WHITE,
                     GFX_ALIGN_CENTER);
}

void scr_info(const char *name, const char *ip, const char *ssid, const char *host)
{
    eyes_draw(0, 0, GFX_W, 22);
    gfx_text_aligned(0, 24, GFX_W, name, 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_hline(20, 33, GFX_W - 40, GFX_WHITE);
    if (!ip) {
        gfx_text_aligned(0, 40, GFX_W, "Sin WiFi ahora mismo", 1, GFX_WHITE, GFX_ALIGN_CENTER);
        gfx_text_aligned(0, 52, GFX_W, "Mantén: cambiar WiFi", 1, GFX_WHITE, GFX_ALIGN_CENTER);
        return;
    }
    char buf[48];
    snprintf(buf, sizeof(buf), "IP %s", ip);
    gfx_text_aligned(0, 37, GFX_W, buf, 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_text_aligned(0, 46, GFX_W, ssid, 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_text_aligned(0, 55, GFX_W, host, 1, GFX_WHITE, GFX_ALIGN_CENTER);
}

void scr_today(const today_vm_t *vm)
{
    char buf[40];
    snprintf(buf, sizeof(buf), "%s %d %s", WDAY_LONG[vm->wday % 7], vm->mday, MON[vm->mon % 12]);
    gfx_text_aligned(0, 0, GFX_W, buf, 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_hline(0, 10, GFX_W, GFX_WHITE);

    /* tomatito = pomodoros de hoy */
    gfx_fill_circle(5, 18, 4, GFX_WHITE);
    gfx_pixel(5, 13, GFX_WHITE);
    snprintf(buf, sizeof(buf), "%d pomo · %d min", vm->focus_today, vm->focus_minutes_today);
    gfx_text(13, 15, buf, 1, GFX_WHITE);

    /* casilla = tareas */
    gfx_rect(1, 26, 8, 8, GFX_WHITE);
    if (vm->pending == 0) {
        gfx_line(2, 30, 4, 32, GFX_WHITE);
        gfx_line(4, 32, 7, 27, GFX_WHITE);
        gfx_text(13, 27, "¡Nada pendiente!", 1, GFX_WHITE);
    } else {
        snprintf(buf, sizeof(buf), "%d tarea%s pendiente%s", vm->pending, vm->pending == 1 ? "" : "s",
                 vm->pending == 1 ? "" : "s");
        gfx_text(13, 27, buf, 1, GFX_WHITE);
    }

    if (vm->next_title && vm->next_title[0]) {
        snprintf(buf, sizeof(buf), "→ %s", vm->next_when ? vm->next_when : "");
        gfx_text(1, 40, buf, 1, GFX_WHITE);
        gfx_text_wrap(1, 49, GFX_W - 2, 2, 8, vm->next_title, GFX_WHITE);
    }
}

void scr_pomodoro(const pomo_vm_t *vm)
{
    compact_eyes(0, 26);
    char buf[24];
    uint32_t r = vm->remaining_s;
    bool waiting = vm->state == 3; /* POMO_WAITING */
    bool paused = vm->state == 2;  /* POMO_PAUSED */
    snprintf(buf, sizeof(buf), "%02lu:%02lu", (unsigned long)(r / 60), (unsigned long)(r % 60));
    int h = 20;
    int w = gfx_big_text_width(h, buf);
    /* en pausa el número parpadea */
    if (!(paused && ((vm->now_ms / 600) & 1))) {
        gfx_big_text((GFX_W - w) / 2, 28, h, buf, GFX_WHITE);
    }

    float prog = vm->total_s ? 1.0f - (float)r / (float)vm->total_s : 0.0f;
    if (vm->state == 0) {
        prog = 0;
    }
    gfx_progress(2, 51, GFX_W - 4, 4, prog);

    const char *label;
    if (vm->state == 0) {
        label = "Toca para empezar";
    } else if (waiting) {
        label = vm->phase == 0 ? "¿Descansamos?" : "¿Seguimos?";
    } else if (paused) {
        label = "En pausa";
    } else if (vm->phase == 0) {
        label = "Concentración";
    } else if (vm->phase == 1) {
        label = "Descanso";
    } else {
        label = "Descanso largo";
    }
    gfx_text(1, 57, label, 1, GFX_WHITE);

    /* puntos del ciclo: llenos = sesiones hechas */
    int every = vm->every > 0 ? vm->every : 4;
    if (every > 8) {
        every = 8;
    }
    for (int i = 0; i < every; i++) {
        int cx = GFX_W - 4 - (every - 1 - i) * 7;
        if (i < vm->done_in_cycle) {
            gfx_fill_circle(cx, 60, 2, GFX_WHITE);
        } else {
            gfx_circle(cx, 60, 2, GFX_WHITE);
        }
    }
}

void scr_tasks(const tasks_vm_t *vm)
{
    char buf[24];
    if (vm->count == 0) {
        compact_eyes(0, 34);
        gfx_text_aligned(0, 40, GFX_W, "¡Todo hecho!", 1, GFX_WHITE, GFX_ALIGN_CENTER);
        gfx_text_aligned(0, 52, GFX_W, "Añádelas en la app", 1, GFX_WHITE, GFX_ALIGN_CENTER);
        return;
    }
    snprintf(buf, sizeof(buf), "Tareas %d/%d", vm->index + 1, vm->count);
    gfx_text(1, 0, buf, 1, GFX_WHITE);
    if (vm->hour >= 0) {
        snprintf(buf, sizeof(buf), "%02d:%02d", vm->hour, vm->min);
        gfx_text_aligned(0, 0, GFX_W - 1, buf, 1, GFX_WHITE, GFX_ALIGN_RIGHT);
    }
    gfx_hline(0, 9, GFX_W, GFX_WHITE);

    gfx_text_wrap(1, 13, GFX_W - 2, 3, 9, vm->title, GFX_WHITE);

    if (vm->pending) {
        /* etiqueta invertida "AHORA" */
        int lw = gfx_text_width("¡AHORA!", 1) + 5;
        gfx_fill_round_rect(0, 42, lw, 11, 3, GFX_WHITE);
        gfx_text(3, 44, "¡AHORA!", 1, GFX_BLACK);
        gfx_text(lw + 4, 44, vm->when ? vm->when : "", 1, GFX_WHITE);
    } else {
        gfx_text(1, 44, vm->when ? vm->when : "", 1, GFX_WHITE);
    }
    gfx_hline(0, 54, GFX_W, GFX_WHITE);
    gfx_text(1, 57, "1:siguiente", 1, GFX_WHITE);
    gfx_text_aligned(0, 57, GFX_W - 1, "2:hecha", 1, GFX_WHITE, GFX_ALIGN_RIGHT);
}

void scr_notify(const char *title, const char *when, int more, uint32_t now_ms)
{
    compact_eyes(0, 24);
    /* campana que se balancea */
    int sw = ((now_ms / 150) % 4) - 1;
    if (sw > 1) {
        sw = 0;
    }
    gfx_fill_circle(6 + sw, 6, 4, GFX_WHITE);
    gfx_fill_rect(2 + sw, 6, 9, 4, GFX_WHITE);
    gfx_pixel(6 + sw, 11, GFX_WHITE);

    gfx_text_wrap(1, 26, GFX_W - 2, 2, 9, title, GFX_WHITE);
    char buf[24];
    if (more > 0) {
        snprintf(buf, sizeof(buf), "%s  (+%d)", when ? when : "", more);
    } else {
        snprintf(buf, sizeof(buf), "%s", when ? when : "");
    }
    gfx_text(1, 45, buf, 1, GFX_WHITE);
    gfx_hline(0, 54, GFX_W, GFX_WHITE);
    gfx_text(1, 57, "1:hecho", 1, GFX_WHITE);
    gfx_text_aligned(0, 57, GFX_W - 1, "2:+10 min", 1, GFX_WHITE, GFX_ALIGN_RIGHT);
}

void scr_message(const char *text)
{
    compact_eyes(0, 24);
    int len = (int)strlen(text);
    /* mensajes cortos en letra grande */
    if (len <= 10 && gfx_text_width(text, 2) <= GFX_W) {
        gfx_text_aligned(0, 34, GFX_W, text, 2, GFX_WHITE, GFX_ALIGN_CENTER);
    } else {
        gfx_text_wrap(1, 27, GFX_W - 2, 4, 9, text, GFX_WHITE);
    }
}

void scr_pin(uint32_t pin, int seconds_left)
{
    char buf[16];
    gfx_text_aligned(0, 1, GFX_W, "Código para la app", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    snprintf(buf, sizeof(buf), "%06lu", (unsigned long)pin);
    int h = 24;
    int w = gfx_big_text_width(h, buf);
    gfx_big_text((GFX_W - w) / 2, 16, h, buf, GFX_WHITE);
    snprintf(buf, sizeof(buf), "%d s", seconds_left);
    gfx_text_aligned(0, 50, GFX_W, "Escríbelo en el móvil", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_progress(20, 60, GFX_W - 40, 3, seconds_left / 120.0f);
}

void scr_setup(const char *ssid, const char *pass, bool details, const uint8_t *modules, int size)
{
    if (details || !modules || size <= 0) {
        gfx_text(0, 0, "Conéctate a mi WiFi:", 1, GFX_WHITE);
        gfx_text(0, 12, "Red:", 1, GFX_WHITE);
        gfx_text(30, 12, ssid, 1, GFX_WHITE);
        gfx_text(0, 23, "Clave:", 1, GFX_WHITE);
        gfx_text(38, 23, pass, 1, GFX_WHITE);
        gfx_text(0, 36, "y abre en la web:", 1, GFX_WHITE);
        gfx_text(0, 46, "192.168.4.1", 1, GFX_WHITE);
        gfx_text_aligned(0, 57, GFX_W - 1, "toca: QR", 1, GFX_WHITE, GFX_ALIGN_RIGHT);
        return;
    }
    /* QR en blanco sobre fondo negro necesita un margen claro alrededor: lo
     * dibujamos como cuadrado blanco y los módulos "negros" en negro. */
    int scale = (size * 2 + 4 <= GFX_H) ? 2 : 1;
    int qw = size * scale;
    int ox = 3, oy = (GFX_H - qw) / 2;
    gfx_fill_rect(ox - 2, oy - 2, qw + 4, qw + 4, GFX_WHITE);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            if (modules[y * size + x]) {
                gfx_fill_rect(ox + x * scale, oy + y * scale, scale, scale, GFX_BLACK);
            }
        }
    }
    int tx = ox + qw + 6;
    int tw = GFX_W - tx;
    gfx_text_aligned(tx, 2, tw, "¡Hola!", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_text_aligned(tx, 16, tw, "Escanea", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_text_aligned(tx, 25, tw, "con el", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_text_aligned(tx, 34, tw, "móvil", 1, GFX_WHITE, GFX_ALIGN_CENTER);
    gfx_text_aligned(tx, 55, tw, "toca:datos", 1, GFX_WHITE, GFX_ALIGN_CENTER);
}

void scr_toast(const char *text)
{
    int w = gfx_text_width(text, 1) + 10;
    if (w > GFX_W) {
        w = GFX_W;
    }
    int x = (GFX_W - w) / 2;
    int y = GFX_H - 14;
    gfx_fill_round_rect(x, y, w, 13, 4, GFX_BLACK);
    gfx_round_rect(x, y, w, 13, 4, GFX_WHITE);
    gfx_text_aligned(x, y + 3, w, text, 1, GFX_WHITE, GFX_ALIGN_CENTER);
}
