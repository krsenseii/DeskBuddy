/*
 * touch.h - Lectura del TTP223 y reconocimiento de gestos por software.
 *
 *   1 toque rápido      -> TOUCH_TAP1
 *   2 toques rápidos    -> TOUCH_TAP2
 *   3 toques rápidos    -> TOUCH_TAP3
 *   mantener pulsado    -> TOUCH_LONG (se emite en cuanto se supera el umbral)
 *   empezar a tocar     -> TOUCH_DOWN (para que los ojos reaccionen al instante)
 */
#pragma once

#include <stdbool.h>

typedef enum {
    TOUCH_DOWN = 0,
    TOUCH_TAP1,
    TOUCH_TAP2,
    TOUCH_TAP3,
    TOUCH_LONG,
} touch_gesture_t;

/* Ventana entre toques y umbral de pulsación larga (ms) */
#define TOUCH_TAP_WINDOW_MS   420
#define TOUCH_LONG_MS         800
#define TOUCH_DEBOUNCE_MS     25

void touch_init(void);

/* Arranca la tarea que vigila el sensor y envía eventos EV_TOUCH a la interfaz. */
void touch_start(void);

/* Lectura directa (para el gesto de reinicio al arrancar). */
bool touch_is_pressed(void);
