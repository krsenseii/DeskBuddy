/*
 * settings.h - Configuración de Desk Buddy (se cambia desde la app).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

#define SETTINGS_MAX_COUNTDOWNS 3

typedef struct {
    char name[24];
    uint16_t year;
    uint8_t month;
    uint8_t day;
} countdown_t;

typedef struct {
    char name[24];            /* nombre del robot */

    /* Pomodoro (minutos) */
    uint8_t pomo_work;
    uint8_t pomo_short;
    uint8_t pomo_long;
    uint8_t pomo_every;       /* descanso largo cada N sesiones */
    bool pomo_auto_break;     /* al acabar la concentración, empieza el descanso solo */
    bool pomo_auto_work;      /* al acabar el descanso, empieza otra sesión sola */

    /* Pantalla */
    uint8_t brightness;       /* 0..100 % */
    bool flip;                /* pantalla girada 180º */
    uint8_t card_timeout_s;   /* segundos que se ve el reloj antes de volver a los ojos */
    bool show_seconds;

    /* Modo noche */
    bool night_enabled;
    uint16_t night_start;     /* minutos desde medianoche */
    uint16_t night_end;
    bool night_screen_off;    /* apagar del todo la pantalla al dormir */

    /* Personalidad */
    uint8_t liveliness;       /* 0..100: cuánto se mueve y hace caras por su cuenta */

    /* Tiempo atmosférico */
    bool weather_enabled;
    float lat;
    float lon;
    char city[32];

    /* Zona horaria POSIX */
    char tz[48];

    /* Cuentas atrás */
    countdown_t countdowns[SETTINGS_MAX_COUNTDOWNS];
} settings_t;

void settings_init(void);

/* Copia la configuración actual (seguro desde cualquier tarea). */
void settings_get(settings_t *out);

/* Sustituye y guarda la configuración. */
void settings_set(const settings_t *in);

void settings_defaults(settings_t *s);
