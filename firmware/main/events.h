/*
 * events.h - Mensajes que los distintos módulos envían a la interfaz.
 *
 * La interfaz (ui.c) es la ÚNICA que dibuja y decide qué pantalla se ve.
 * El resto de módulos (táctil, Pomodoro, tareas, WiFi, API de la app...) solo
 * le "avisan" poniendo un evento en su cola con ui_post().
 */
#pragma once

#include <stdint.h>

typedef enum {
    EV_TOUCH = 1,        /* a = gesto (touch_gesture_t)                         */
    EV_TASK_DUE,         /* a = id de la tarea que toca recordar                */
    EV_POMO_PHASE_END,   /* a = fase terminada, b = siguiente fase, c = arranca sola */
    EV_POMO_CHANGED,     /* el Pomodoro se ha iniciado/parado desde la app      */
    EV_MESSAGE,          /* hay un mensaje nuevo de la app                      */
    EV_EXPRESSION,       /* a = expresión, b = milisegundos                     */
    EV_PAIR_PIN,         /* a = PIN de emparejamiento a mostrar (0 = ocultar)   */
    EV_PAIR_DONE,        /* emparejado con éxito                                */
    EV_WIFI,             /* a = estado WiFi (wifi_state_t)                      */
    EV_SETTINGS,         /* se han cambiado ajustes                             */
    EV_IDENTIFY,         /* la app pide "¿dónde estás?"                         */
    EV_TASKS_CHANGED,    /* lista de tareas modificada desde la app             */
    EV_TIME_SYNCED,      /* la hora se ha sincronizado por primera vez          */
} ui_event_type_t;

typedef struct {
    ui_event_type_t type;
    int32_t a;
    int32_t b;
    int32_t c;
} ui_event_t;

/* Encola un evento para la interfaz (seguro desde cualquier tarea). */
void ui_post(ui_event_type_t type, int32_t a, int32_t b, int32_t c);
