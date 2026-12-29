/*
 * wifi_mgr.h - Conexión WiFi y modo configuración (portal cautivo).
 *
 * Lógica:
 *  - Sin credenciales guardadas -> abre el portal "DeskBuddy-XXXX" (QR en pantalla).
 *  - Con credenciales -> se conecta y, si se cae, reintenta en segundo plano
 *    SIN volver a abrir el portal (un corte de Internet no debe molestar).
 *  - Excepción: si NUNCA ha llegado a conectar con esas credenciales (contraseña
 *    mal escrita) y pasan 40 s, vuelve al portal para poder corregirlas.
 *  - Mantener el sensor tocado 5 s al encender borra el WiFi (gesto de reinicio).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    WIFI_ST_IDLE = 0,
    WIFI_ST_CONNECTING,
    WIFI_ST_CONNECTED,
    WIFI_ST_RETRYING,   /* se ha caído; reintentando en segundo plano */
    WIFI_ST_PORTAL,     /* modo configuración */
} wifi_state_t;

void wifi_mgr_start(void);

wifi_state_t wifi_mgr_state(void);
bool wifi_mgr_is_connected(void);

/* Datos para mostrar en pantalla / API */
const char *wifi_mgr_ap_ssid(void);
const char *wifi_mgr_ap_pass(void);
const char *wifi_mgr_hostname(void);
void wifi_mgr_ip_str(char *out, int len);
void wifi_mgr_sta_ssid(char *out, int len);
int wifi_mgr_rssi(void);

/* Guarda nuevas credenciales (desde el portal). No reinicia. */
void wifi_mgr_save_credentials(const char *ssid, const char *pass);

/* Borra las credenciales (la próxima vez arrancará el portal). No reinicia. */
void wifi_mgr_forget(void);

/* Abre el portal de configuración en el próximo arranque y reinicia ya.
 * Las credenciales guardadas no se borran: si no se completa, el siguiente
 * reinicio vuelve a intentar la WiFi de siempre. Para cuando cambia el router. */
void wifi_mgr_request_portal(void);

/* Escaneo de redes para el portal: JSON [{"ssid":..,"rssi":..,"lock":true},...] */
char *wifi_mgr_scan_json(void);
