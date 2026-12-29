/*
 * settings.c - Carga/guarda la configuración en NVS con un número de versión,
 * así si en el futuro cambia la estructura se vuelve a los valores por defecto.
 */
#include "settings.h"
#include "storage.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#define SETTINGS_VERSION 3

typedef struct {
    uint32_t version;
    settings_t s;
} settings_blob_t;

static const char *TAG = "settings";
static settings_t s_settings;
static SemaphoreHandle_t s_lock;

void settings_defaults(settings_t *s)
{
    memset(s, 0, sizeof(*s));
    strcpy(s->name, "SRAND");
    s->pomo_work = 25;
    s->pomo_short = 5;
    s->pomo_long = 15;
    s->pomo_every = 4;
    s->pomo_auto_break = true;
    s->pomo_auto_work = false;
    s->brightness = 80;
    s->flip = false;
    s->card_timeout_s = 8;
    s->show_seconds = false;
    s->night_enabled = true;
    s->night_start = 23 * 60;
    s->night_end = 7 * 60 + 30;
    s->night_screen_off = false;
    s->liveliness = 60;
    s->weather_enabled = false;
    s->lat = 40.4168f;  /* Madrid por defecto */
    s->lon = -3.7038f;
    strcpy(s->city, "Madrid");
    strcpy(s->tz, "CET-1CEST,M3.5.0,M10.5.0/3");
}

void settings_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    static settings_blob_t blob;
    if (storage_get_blob("settings", &blob, sizeof(blob)) && blob.version == SETTINGS_VERSION) {
        s_settings = blob.s;
        /* por seguridad, cadenas siempre terminadas */
        s_settings.name[sizeof(s_settings.name) - 1] = 0;
        s_settings.city[sizeof(s_settings.city) - 1] = 0;
        s_settings.tz[sizeof(s_settings.tz) - 1] = 0;
        ESP_LOGI(TAG, "Configuración cargada (%s)", s_settings.name);
    } else {
        settings_defaults(&s_settings);
        ESP_LOGI(TAG, "Configuración por defecto");
    }
}

void settings_get(settings_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_settings;
    xSemaphoreGive(s_lock);
}

void settings_set(const settings_t *in)
{
    static settings_blob_t blob;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_settings = *in;
    blob.version = SETTINGS_VERSION;
    blob.s = s_settings;
    storage_set_blob("settings", &blob, sizeof(blob));
    xSemaphoreGive(s_lock);
}
