/*
 * storage.h - Persistencia sencilla en NVS (memoria flash no volátil).
 *
 * Todo Desk Buddy guarda sus datos en el espacio de nombres "buddy".
 * Las credenciales WiFi las guarda el propio driver WiFi de ESP-IDF.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

esp_err_t storage_init(void);

/* Lee un blob. Devuelve true si existía y tenía exactamente el tamaño esperado. */
bool storage_get_blob(const char *key, void *buf, size_t len);
esp_err_t storage_set_blob(const char *key, const void *buf, size_t len);

bool storage_get_str(const char *key, char *buf, size_t len);
esp_err_t storage_set_str(const char *key, const char *value);

bool storage_get_u32(const char *key, uint32_t *value);
esp_err_t storage_set_u32(const char *key, uint32_t value);

esp_err_t storage_erase(const char *key);

/* Borra todos los datos de Desk Buddy (no el WiFi). */
esp_err_t storage_erase_all(void);
