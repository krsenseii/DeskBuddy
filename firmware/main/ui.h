/*
 * ui.h - Interfaz: máquina de estados de pantallas, animación y gestos.
 */
#pragma once

#include <stdbool.h>
#include "eyes.h"

#define UI_MESSAGE_LEN 160

/* Crea la cola de eventos y la tarea de dibujo (~30 fps). */
void ui_start(void);

/* Mensaje cariñoso desde la app (persistente hasta que se toque). text = NULL lo borra. */
void ui_set_message(const char *text, eyes_expr_t expr);
bool ui_get_message(char *out, int len);

eyes_expr_t ui_current_expression(void);
bool ui_is_night(void);
const char *ui_screen_name(void);
