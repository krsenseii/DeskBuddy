/*
 * clock_mgr.h - Hora local con SNTP (sin RTC externo).
 *
 * El ESP32 mantiene la hora con su propio temporizador; SNTP solo la corrige
 * cada cierto tiempo, así que si se va Internet el reloj sigue funcionando.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

void clock_init(const char *posix_tz);
void clock_set_tz(const char *posix_tz);

/* Llamar cuando haya conexión a Internet. */
void clock_start_sntp(void);

/* ¿La hora es fiable? (sincronizada por SNTP o por la app) */
bool clock_is_valid(void);

/* Ajuste manual de la hora (la app lo hace si no hay SNTP). */
void clock_set_epoch(time_t epoch);

time_t clock_now(void);
void clock_local(struct tm *out);

/* Número de día local (días desde 1970-01-01) para una fecha. */
int32_t clock_day_number(int year, int month /*1-12*/, int day);

/* Utilidades de texto en castellano */
const char *clock_weekday_short(int wday);  /* 0 = domingo */
const char *clock_month_short(int mon);     /* 0 = enero */
