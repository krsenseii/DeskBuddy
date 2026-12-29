/*
 * eyes.h - Los ojos de Desk Buddy: la identidad del robot.
 *
 * Los ojos se dibujan de forma procedural (rectángulos redondeados,
 * "párpados" que recortan la forma, corazones...) y todos los parámetros
 * se interpolan suavemente, así cualquier cambio de expresión se anima solo.
 *
 * Sin dependencias de ESP-IDF (se puede simular en el PC).
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    EYES_NEUTRAL = 0,
    EYES_HAPPY,       /* ojos en arco ^ ^              */
    EYES_SAD,         /* párpado caído hacia fuera     */
    EYES_FOCUSED,     /* concentrado (Pomodoro)        */
    EYES_SURPRISED,   /* grandes y redondos            */
    EYES_SLEEPY,      /* medio cerrados                */
    EYES_ASLEEP,      /* cerrados, durmiendo           */
    EYES_LOVE,        /* corazones                     */
    EYES_WINK,        /* guiño                         */
    EYES_SUSPICIOUS,  /* uno entornado                 */
    EYES_CURIOUS,     /* uno más grande que otro       */
    EYES_EXCITED,     /* alegría con saltitos          */
    EYES_EXPR_COUNT
} eyes_expr_t;

void eyes_init(uint32_t seed);

/* Expresión "de fondo" (la que se mantiene). */
void eyes_set_expression(eyes_expr_t e);
eyes_expr_t eyes_get_expression(void);

/* Expresión temporal: durante ms milisegundos y luego vuelve a la de fondo. */
void eyes_flash_expression(eyes_expr_t e, uint32_t ms);

/* Mirar a un punto (-1..1 en x e y) durante hold_ms. */
void eyes_look(float x, float y, uint32_t hold_ms);

void eyes_blink(void);
void eyes_bounce(void);

/* Activa/desactiva el comportamiento autónomo (parpadeos y miradas al azar). */
void eyes_set_idle(bool enabled);

/* Avanza la animación. now_ms = tiempo actual, dt = segundos desde la última llamada. */
void eyes_update(uint32_t now_ms, float dt);

/* Dibuja los ojos dentro del rectángulo indicado. Se escalan con la altura. */
void eyes_draw(int x, int y, int w, int h);

const char *eyes_expr_name(eyes_expr_t e);
eyes_expr_t eyes_expr_from_name(const char *name);
