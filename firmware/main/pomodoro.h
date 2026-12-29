/*
 * pomodoro.h - Temporizador Pomodoro local (no necesita Internet).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    POMO_IDLE = 0,   /* parado                                          */
    POMO_RUNNING,    /* contando                                        */
    POMO_PAUSED,     /* en pausa                                        */
    POMO_WAITING,    /* fase terminada, esperando a que el usuario siga */
} pomo_state_t;

typedef enum {
    PHASE_WORK = 0,
    PHASE_SHORT_BREAK,
    PHASE_LONG_BREAK,
} pomo_phase_t;

typedef struct {
    pomo_state_t state;
    pomo_phase_t phase;
    uint32_t remaining_s;
    uint32_t total_s;
    uint8_t done_in_cycle;  /* sesiones de concentración completadas en el ciclo actual */
    uint8_t every;          /* descanso largo cada N */
} pomo_status_t;

typedef struct {
    uint16_t today;
    uint32_t total;
    uint16_t week[7];       /* week[0] = hoy, week[1] = ayer, ... */
    uint32_t focus_minutes_total;
} pomo_stats_t;

void pomodoro_init(void);

void pomodoro_start(void);        /* empieza una sesión de concentración nueva */
void pomodoro_pause(void);
void pomodoro_resume(void);
void pomodoro_toggle(void);       /* pausa/reanuda, o arranca la siguiente fase si espera */
void pomodoro_stop(void);
void pomodoro_skip(void);         /* salta a la siguiente fase */
void pomodoro_next(void);         /* arranca la fase pendiente (estado WAITING) */

/* Llamar periódicamente: comprueba si ha terminado la fase. */
void pomodoro_tick(void);

void pomodoro_get_status(pomo_status_t *out);
void pomodoro_get_stats(pomo_stats_t *out);

/* Llamar periódicamente con el número de día local (días desde 1970):
 * cuando cambia el día, mueve el historial semanal. */
void pomodoro_roll_day(int32_t day_number);

const char *pomodoro_phase_name(pomo_phase_t p);
