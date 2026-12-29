/*
 * dns_server.c - Servidor DNS "comodín" sobre UDP 53.
 */
#include "dns_server.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "esp_log.h"

static const char *TAG = "dns";
static bool s_running;

#define AP_IP_0 192
#define AP_IP_1 168
#define AP_IP_2 4
#define AP_IP_3 1

static void dns_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "socket");
        vTaskDelete(NULL);
        return;
    }
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(53),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "bind");
        close(sock);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "DNS cautivo activo");

    uint8_t buf[512];
    for (;;) {
        struct sockaddr_in from;
        socklen_t flen = sizeof(from);
        int len = recvfrom(sock, buf, sizeof(buf) - 16, 0, (struct sockaddr *)&from, &flen);
        if (len < 12) {
            continue;
        }
        /* Cabecera: solo respondemos a consultas estándar (QR=0, OPCODE=0) */
        if (buf[2] & 0x80) {
            continue;
        }
        uint16_t qd = (buf[4] << 8) | buf[5];
        if (qd < 1) {
            continue;
        }
        /* Recorrer el nombre de la primera pregunta */
        int p = 12;
        while (p < len && buf[p] != 0) {
            p += buf[p] + 1;
        }
        p += 1; /* cero final */
        if (p + 4 > len) {
            continue;
        }
        uint16_t qtype = (buf[p] << 8) | buf[p + 1];
        p += 4; /* tipo + clase */

        /* Respuesta: misma cabecera con flags de respuesta, 1 pregunta */
        buf[2] = 0x81; /* QR=1, RD=1 */
        buf[3] = 0x80; /* RA=1, sin error */
        buf[4] = 0;
        buf[5] = 1;
        buf[8] = buf[9] = buf[10] = buf[11] = 0;
        int out = p;
        if (qtype == 1) { /* registro A */
            buf[6] = 0;
            buf[7] = 1;
            const uint8_t ans[] = {
                0xC0, 0x0C,             /* puntero al nombre de la pregunta */
                0x00, 0x01, 0x00, 0x01, /* tipo A, clase IN */
                0x00, 0x00, 0x00, 0x3C, /* TTL 60 s */
                0x00, 0x04,             /* 4 bytes */
                AP_IP_0, AP_IP_1, AP_IP_2, AP_IP_3,
            };
            memcpy(buf + out, ans, sizeof(ans));
            out += sizeof(ans);
        } else {
            buf[6] = buf[7] = 0; /* sin respuestas (p. ej. AAAA) */
        }
        sendto(sock, buf, out, 0, (struct sockaddr *)&from, flen);
    }
}

void dns_server_start(void)
{
    if (s_running) {
        return;
    }
    s_running = true;
    xTaskCreate(dns_task, "dns", 3072, NULL, 4, NULL);
}
