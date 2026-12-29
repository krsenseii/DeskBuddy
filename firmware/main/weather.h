/*
 * weather.h - Tiempo atmosférico desde Open-Meteo (gratis y sin clave).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

typedef enum {
    WX_CLEAR = 0,
    WX_PARTLY,
    WX_CLOUDY,
    WX_FOG,
    WX_DRIZZLE,
    WX_RAIN,
    WX_SNOW,
    WX_STORM,
} wx_kind_t;

typedef struct {
    bool valid;
    float temp;        /* ºC ahora */
    float tmax;        /* máxima de hoy */
    float tmin;        /* mínima de hoy */
    int code;          /* código WMO */
    bool is_day;
    int rain_prob;     /* % máximo de lluvia hoy (-1 si no hay dato) */
    time_t updated;
} weather_t;

void weather_start(void);
void weather_refresh_now(void);
void weather_get(weather_t *out);

wx_kind_t weather_kind(int wmo_code);
const char *weather_desc(int wmo_code);   /* texto corto en castellano */

/* Dibuja un icono procedimental de ~size x size píxeles. */
void weather_draw_icon(int x, int y, int size, wx_kind_t kind, bool is_day);
