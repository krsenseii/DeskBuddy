/*
 * wifi_mgr.c - Gestión de WiFi: estación (STA) o punto de acceso con portal.
 */
#include "wifi_mgr.h"
#include "storage.h"
#include "events.h"
#include "clock_mgr.h"
#include "portal.h"
#include "dns_server.h"
#include "api.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_system.h"
#include "cJSON.h"

static const char *TAG = "wifi";

#define FIRST_CONNECT_TIMEOUT_US  (40LL * 1000000LL)

static wifi_state_t s_state = WIFI_ST_IDLE;
static esp_netif_t *s_sta_netif;
static esp_netif_t *s_ap_netif;
static char s_ap_ssid[24];
static char s_ap_pass[12];
static char s_hostname[24];
static char s_ssid[33];
static bool s_ok_once;
static int s_retry;
static esp_timer_handle_t s_retry_timer;
static esp_timer_handle_t s_first_timer;

static void set_state(wifi_state_t st)
{
    if (s_state != st) {
        s_state = st;
        ui_post(EV_WIFI, st, 0, 0);
    }
}

/* Nombre y contraseña del punto de acceso, derivados de la MAC: cada
 * Desk Buddy tiene los suyos y no cambian nunca. */
static void make_identity(void)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "SRAND-%02X%02X", mac[4], mac[5]);
    snprintf(s_hostname, sizeof(s_hostname), "deskbuddy-%02x%02x", mac[4], mac[5]);
    uint32_t v = ((uint32_t)mac[2] << 24) | ((uint32_t)mac[3] << 16) | ((uint32_t)mac[4] << 8) | mac[5];
    v = v * 2654435761u ^ 0x5bd1e995u;
    snprintf(s_ap_pass, sizeof(s_ap_pass), "%08lu", (unsigned long)(v % 100000000u));
}

static void start_portal(void)
{
    ESP_LOGW(TAG, "Abriendo portal de configuración %s", s_ap_ssid);
    if (s_first_timer) {
        esp_timer_stop(s_first_timer);
    }
    esp_timer_stop(s_retry_timer);
    esp_wifi_disconnect();
    esp_wifi_stop();

    if (!s_ap_netif) {
        s_ap_netif = esp_netif_create_default_wifi_ap();
    }
    wifi_config_t ap = {0};
    strncpy((char *)ap.ap.ssid, s_ap_ssid, sizeof(ap.ap.ssid));
    ap.ap.ssid_len = strlen(s_ap_ssid);
    strncpy((char *)ap.ap.password, s_ap_pass, sizeof(ap.ap.password));
    ap.ap.channel = 6;
    ap.ap.max_connection = 3;
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.pmf_cfg.required = false;

    /* APSTA: el AP para el móvil y la STA solo para poder escanear redes */
    wifi_config_t sta_empty = {0};
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_AP, &ap);
    esp_wifi_set_config(WIFI_IF_STA, &sta_empty);
    esp_wifi_start();

    dns_server_start();
    portal_start();
    set_state(WIFI_ST_PORTAL);
}

static void connect_now(void *arg)
{
    if (s_state != WIFI_ST_PORTAL) {
        esp_wifi_connect();
    }
}

static void first_timeout(void *arg)
{
    if (!s_ok_once && s_state != WIFI_ST_CONNECTED && s_state != WIFI_ST_PORTAL) {
        ESP_LOGW(TAG, "No conecta y nunca lo ha hecho: ¿contraseña mal? -> portal");
        start_portal();
    }
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (s_state == WIFI_ST_PORTAL) {
        return;
    }
    if (id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = data;
        /* Espera creciente: 1, 2, 4, 8, 16, 30, 30... segundos */
        int delay_s = 1 << (s_retry < 5 ? s_retry : 5);
        if (delay_s > 30) {
            delay_s = 30;
        }
        s_retry++;
        ESP_LOGW(TAG, "Desconectado (motivo %d), reintento en %d s", d ? d->reason : -1, delay_s);
        set_state(s_ok_once ? WIFI_ST_RETRYING : WIFI_ST_CONNECTING);
        esp_timer_stop(s_retry_timer);
        esp_timer_start_once(s_retry_timer, (uint64_t)delay_s * 1000000ULL);
    }
}

static void on_ip_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id != IP_EVENT_STA_GOT_IP) {
        return;
    }
    ip_event_got_ip_t *e = data;
    ESP_LOGI(TAG, "Conectado, IP " IPSTR, IP2STR(&e->ip_info.ip));
    s_retry = 0;
    if (!s_ok_once) {
        s_ok_once = true;
        storage_set_u32("wifi_ok", 1);
    }
    if (s_first_timer) {
        esp_timer_stop(s_first_timer);
    }
    set_state(WIFI_ST_CONNECTED);
    clock_start_sntp();
    api_start(); /* servidor para la app + anuncio mDNS (solo la primera vez) */
}

void wifi_mgr_start(void)
{
    make_identity();

    ESP_ERROR_CHECK(esp_netif_init());
    s_sta_netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(s_sta_netif, s_hostname);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    esp_wifi_set_storage(WIFI_STORAGE_RAM); /* las credenciales las guardamos nosotros */

    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip_event, NULL);

    const esp_timer_create_args_t rt = {.callback = connect_now, .name = "wifi_retry"};
    esp_timer_create(&rt, &s_retry_timer);

    char pass[65] = {0};
    bool have = storage_get_str("wifi_ssid", s_ssid, sizeof(s_ssid)) && s_ssid[0];
    storage_get_str("wifi_pass", pass, sizeof(pass));
    uint32_t ok = 0;
    storage_get_u32("wifi_ok", &ok);
    s_ok_once = ok != 0;

    uint32_t req = 0;
    if (storage_get_u32("portal_req", &req) && req) {
        storage_erase("portal_req"); /* solo una vez */
        have = false;
    }

    if (!have) {
        start_portal();
        return;
    }

    wifi_config_t sta = {0};
    strncpy((char *)sta.sta.ssid, s_ssid, sizeof(sta.sta.ssid));
    strncpy((char *)sta.sta.password, pass, sizeof(sta.sta.password));
    sta.sta.threshold.authmode = pass[0] ? WIFI_AUTH_WEP : WIFI_AUTH_OPEN;
    sta.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    sta.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    sta.sta.pmf_cfg.capable = true;

    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &sta);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    set_state(WIFI_ST_CONNECTING);
    esp_wifi_start();

    if (!s_ok_once) {
        const esp_timer_create_args_t ft = {.callback = first_timeout, .name = "wifi_first"};
        esp_timer_create(&ft, &s_first_timer);
        esp_timer_start_once(s_first_timer, FIRST_CONNECT_TIMEOUT_US);
    }
}

wifi_state_t wifi_mgr_state(void)
{
    return s_state;
}

bool wifi_mgr_is_connected(void)
{
    return s_state == WIFI_ST_CONNECTED;
}

const char *wifi_mgr_ap_ssid(void)
{
    return s_ap_ssid;
}

const char *wifi_mgr_ap_pass(void)
{
    return s_ap_pass;
}

const char *wifi_mgr_hostname(void)
{
    return s_hostname;
}

void wifi_mgr_ip_str(char *out, int len)
{
    esp_netif_ip_info_t ip = {0};
    esp_netif_t *n = (s_state == WIFI_ST_PORTAL) ? s_ap_netif : s_sta_netif;
    if (n && esp_netif_get_ip_info(n, &ip) == ESP_OK && ip.ip.addr) {
        snprintf(out, len, IPSTR, IP2STR(&ip.ip));
    } else {
        snprintf(out, len, "-");
    }
}

void wifi_mgr_sta_ssid(char *out, int len)
{
    snprintf(out, len, "%s", s_ssid);
}

int wifi_mgr_rssi(void)
{
    wifi_ap_record_t ap;
    if (s_state == WIFI_ST_CONNECTED && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        return ap.rssi;
    }
    return 0;
}

void wifi_mgr_save_credentials(const char *ssid, const char *pass)
{
    storage_set_str("wifi_ssid", ssid);
    storage_set_str("wifi_pass", pass ? pass : "");
    storage_set_u32("wifi_ok", 0); /* aún no sabemos si son correctas */
}

void wifi_mgr_request_portal(void)
{
    storage_set_u32("portal_req", 1);
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
}

void wifi_mgr_forget(void)
{
    storage_erase("wifi_ssid");
    storage_erase("wifi_pass");
    storage_erase("wifi_ok");
}

char *wifi_mgr_scan_json(void)
{
    wifi_scan_config_t sc = {.show_hidden = false};
    cJSON *arr = cJSON_CreateArray();
    if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
        uint16_t n = 20;
        wifi_ap_record_t *recs = calloc(n, sizeof(wifi_ap_record_t));
        if (recs && esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK) {
            for (int i = 0; i < n; i++) {
                const char *ssid = (const char *)recs[i].ssid;
                if (!ssid[0]) {
                    continue;
                }
                /* quitar duplicados (varias antenas con el mismo nombre) */
                bool dup = false;
                for (int j = 0; j < i; j++) {
                    if (strcmp(ssid, (const char *)recs[j].ssid) == 0) {
                        dup = true;
                        break;
                    }
                }
                if (dup) {
                    continue;
                }
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "ssid", ssid);
                cJSON_AddNumberToObject(o, "rssi", recs[i].rssi);
                cJSON_AddBoolToObject(o, "lock", recs[i].authmode != WIFI_AUTH_OPEN);
                cJSON_AddItemToArray(arr, o);
            }
        }
        free(recs);
    }
    char *s = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    return s;
}
