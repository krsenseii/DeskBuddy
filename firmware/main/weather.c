/*
 * weather.c - Descarga el tiempo de Open-Meteo cada 30 minutos.
 *
 * Usa HTTPS con el paquete de certificados raíz de ESP-IDF (crt bundle).
 * Si no hay Internet simplemente se queda con el último dato.
 */
#include "weather.h"
#include "settings.h"
#include "wifi_mgr.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "cJSON.h"

static const char *TAG = "weather";

#define WEATHER_PERIOD_MS   (30 * 60 * 1000)
#define WEATHER_RETRY_MS    (2 * 60 * 1000)
#define RESP_MAX            2048

static weather_t s_wx;
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task;

static bool fetch(float lat, float lon, weather_t *out)
{
    char url[256];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,weather_code,is_day"
             "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max"
             "&timezone=auto&forecast_days=1",
             lat, lon);

    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
    };
    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (!cli) {
        return false;
    }
    bool ok = false;
    char *buf = malloc(RESP_MAX);
    if (!buf) {
        esp_http_client_cleanup(cli);
        return false;
    }
    if (esp_http_client_open(cli, 0) == ESP_OK) {
        esp_http_client_fetch_headers(cli);
        int status = esp_http_client_get_status_code(cli);
        int total = 0;
        int r;
        while (total < RESP_MAX - 1 &&
               (r = esp_http_client_read(cli, buf + total, RESP_MAX - 1 - total)) > 0) {
            total += r;
        }
        buf[total] = 0;
        if (status == 200 && total > 0) {
            cJSON *root = cJSON_Parse(buf);
            if (root) {
                cJSON *cur = cJSON_GetObjectItem(root, "current");
                cJSON *daily = cJSON_GetObjectItem(root, "daily");
                cJSON *t = cur ? cJSON_GetObjectItem(cur, "temperature_2m") : NULL;
                cJSON *c = cur ? cJSON_GetObjectItem(cur, "weather_code") : NULL;
                cJSON *d = cur ? cJSON_GetObjectItem(cur, "is_day") : NULL;
                if (cJSON_IsNumber(t) && cJSON_IsNumber(c)) {
                    memset(out, 0, sizeof(*out));
                    out->temp = (float)t->valuedouble;
                    out->code = c->valueint;
                    out->is_day = cJSON_IsNumber(d) ? d->valueint != 0 : true;
                    out->tmax = out->tmin = out->temp;
                    out->rain_prob = -1;
                    if (daily) {
                        cJSON *mx = cJSON_GetArrayItem(cJSON_GetObjectItem(daily, "temperature_2m_max"), 0);
                        cJSON *mn = cJSON_GetArrayItem(cJSON_GetObjectItem(daily, "temperature_2m_min"), 0);
                        cJSON *pp = cJSON_GetArrayItem(cJSON_GetObjectItem(daily, "precipitation_probability_max"), 0);
                        if (cJSON_IsNumber(mx)) {
                            out->tmax = (float)mx->valuedouble;
                        }
                        if (cJSON_IsNumber(mn)) {
                            out->tmin = (float)mn->valuedouble;
                        }
                        if (cJSON_IsNumber(pp)) {
                            out->rain_prob = pp->valueint;
                        }
                    }
                    out->valid = true;
                    out->updated = time(NULL);
                    ok = true;
                }
                cJSON_Delete(root);
            }
        } else {
            ESP_LOGW(TAG, "HTTP %d", status);
        }
    }
    esp_http_client_close(cli);
    esp_http_client_cleanup(cli);
    free(buf);
    return ok;
}

static void weather_task(void *arg)
{
    for (;;) {
        settings_t st;
        settings_get(&st);
        uint32_t wait = WEATHER_PERIOD_MS;
        if (st.weather_enabled && wifi_mgr_is_connected()) {
            weather_t w;
            if (fetch(st.lat, st.lon, &w)) {
                xSemaphoreTake(s_lock, portMAX_DELAY);
                s_wx = w;
                xSemaphoreGive(s_lock);
                ESP_LOGI(TAG, "%.1f ºC, código %d", w.temp, w.code);
            } else {
                ESP_LOGW(TAG, "No se pudo obtener el tiempo");
                wait = WEATHER_RETRY_MS;
            }
        } else if (st.weather_enabled) {
            wait = 15000; /* esperar a tener WiFi */
        }
        /* Se despierta antes si alguien llama a weather_refresh_now() */
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait));
    }
}

void weather_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    xTaskCreate(weather_task, "weather", 6144, NULL, 3, &s_task);
}

void weather_refresh_now(void)
{
    if (s_task) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_wx.valid = false;
        xSemaphoreGive(s_lock);
        xTaskNotifyGive(s_task);
    }
}

void weather_get(weather_t *out)
{
    if (!s_lock) {
        memset(out, 0, sizeof(*out));
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_wx;
    xSemaphoreGive(s_lock);
}
