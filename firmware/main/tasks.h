/*
 * tasks.h - Tareas y recordatorios guardados en el propio Desk Buddy.
 *
 * Las tareas se crean desde la app y se guardan en NVS, así los
 * recordatorios funcionan aunque se vaya Internet o se reinicie.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <time.h>

#define TASKS_MAX       40
#define TASK_TITLE_LEN  64

typedef enum {
    TASK_TODO = 0,   /* sin hora: solo aparece en la lista        */
    TASK_ONCE,       /* un día y hora concretos                   */
    TASK_DAILY,      /* todos los días a una hora                 */
    TASK_WEEKLY,     /* ciertos días de la semana a una hora      */
} task_type_t;

#define TASKF_DONE     0x01   /* completada (solo TODO / ONCE)          */
#define TASKF_REMIND   0x02   /* avisar en Desk Buddy                   */
#define TASKF_PENDING  0x04   /* aviso activo esperando confirmación    */

typedef struct {
    uint16_t id;
    uint8_t type;            /* task_type_t */
    uint8_t days;            /* bit0 = lunes ... bit6 = domingo (TASK_WEEKLY) */
    uint8_t hour;
    uint8_t minute;
    uint8_t month;           /* 1..12 (TASK_ONCE) */
    uint8_t day;             /* 1..31 (TASK_ONCE) */
    uint16_t year;           /* (TASK_ONCE) */
    uint8_t flags;
    uint8_t reserved;
    int64_t last_fired;      /* última ocurrencia ya avisada (epoch) */
    int64_t snooze_until;    /* volver a avisar en este instante (0 = no) */
    char title[TASK_TITLE_LEN];
} task_t;

void tasks_init(void);

int tasks_list(task_t *out, int max);
bool tasks_get(uint16_t id, task_t *out);

/* Devuelve el id nuevo o -1 si la lista está llena. */
int tasks_add(const task_t *t);
bool tasks_update(uint16_t id, const task_t *t);
bool tasks_delete(uint16_t id);

/* Confirma el aviso (y marca como hecha si es de un solo día). */
bool tasks_complete(uint16_t id);
bool tasks_snooze(uint16_t id, int minutes);

/* Revisa si toca avisar de alguna tarea. Llamar cada segundo con hora válida. */
void tasks_check(time_t now);

/* Primera tarea con aviso pendiente (-1 si no hay) y cuántas hay. */
int tasks_first_pending(int *count);

/* Siguiente vez que "suena" la tarea después de 'after' (-1 si nunca). */
time_t tasks_next_occurrence(const task_t *t, time_t after);

/* Agenda para la pantalla: tareas no hechas ordenadas (avisos pendientes primero,
 * luego por hora de la próxima ocurrencia y al final las que no tienen hora). */
typedef struct {
    uint16_t id;
    bool pending;
    time_t when;             /* -1 si no tiene hora */
    char title[TASK_TITLE_LEN];
} agenda_item_t;

int tasks_agenda(agenda_item_t *out, int max, time_t now);
