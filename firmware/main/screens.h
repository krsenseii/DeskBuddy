/*
 * screens.h - Dibujo de cada pantalla.
 *
 * Estas funciones SOLO dibujan en el framebuffer a partir de los datos que
 * reciben (no leen sensores ni NVS). Por eso se pueden probar en el PC con
 * el simulador (firmware/sim) y ver cómo queda cada pantalla sin la placa.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Ojos a pantalla completa. progress < 0 = sin barra de Pomodoro. */
void scr_eyes(float pomo_progress, bool zzz, bool badge, uint32_t now_ms);

typedef struct {
    bool time_valid;
    int hour, min, sec;
    bool show_seconds;
    int wday;            /* 0 = domingo */
    int mday;
    int mon;             /* 0 = enero */
    bool wx_valid;
    int temp;
    int wx_kind;         /* wx_kind_t */
    bool is_day;
    bool online;
} clock_vm_t;
void scr_clock(const clock_vm_t *vm);

typedef struct {
    bool enabled;
    bool valid;
    int temp, tmax, tmin;
    int wx_kind;
    bool is_day;
    const char *desc;
    int rain_prob;
    const char *city;
} weather_vm_t;
void scr_weather(const weather_vm_t *vm);

typedef struct {
    const char *name;
    int days;            /* días que faltan (0 = hoy, <0 = ya pasó) */
} countdown_vm_t;
void scr_countdown(const countdown_vm_t *vm);

typedef struct {
    int wday, mday, mon;
    int focus_today;
    int focus_minutes_today;
    int pending;          /* tareas sin hacer */
    const char *next_title;
    const char *next_when;   /* "18:30", "mañana 9:00"... */
} today_vm_t;
void scr_today(const today_vm_t *vm);

/* Tarjeta "¿quién soy?": nombre, red e IP (ip = NULL si no hay WiFi) */
void scr_info(const char *name, const char *ip, const char *ssid, const char *host);

typedef struct {
    int state;            /* pomo_state_t */
    int phase;            /* pomo_phase_t */
    uint32_t remaining_s;
    uint32_t total_s;
    int done_in_cycle;
    int every;
    uint32_t now_ms;      /* para parpadeos */
} pomo_vm_t;
void scr_pomodoro(const pomo_vm_t *vm);

typedef struct {
    int index;            /* 0..count-1 */
    int count;
    const char *title;
    const char *when;
    bool pending;
    int hour, min;        /* hora actual para la cabecera (-1 = desconocida) */
} tasks_vm_t;
void scr_tasks(const tasks_vm_t *vm);

void scr_notify(const char *title, const char *when, int more, uint32_t now_ms);
void scr_message(const char *text);
void scr_pin(uint32_t pin, int seconds_left);

/* QR: modules[y * size + x] != 0 = módulo negro */
void scr_setup(const char *ssid, const char *pass, bool details,
               const uint8_t *modules, int size);

void scr_toast(const char *text);

/* Dibuja "zzz" animados (modo noche) */
void scr_zzz(int x, int y, uint32_t now_ms);
