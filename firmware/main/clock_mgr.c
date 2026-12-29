/*
 * clock_mgr.c - SNTP + zona horaria POSIX.
 *
 * Europe/Madrid en formato POSIX: "CET-1CEST,M3.5.0,M10.5.0/3"
 *   CET-1   -> horario de invierno UTC+1
 *   CEST    -> horario de verano (UTC+2)
 *   M3.5.0  -> empieza el último domingo de marzo
 *   M10.5.0/3 -> termina el último domingo de octubre a las 3:00
 */
#include "clock_mgr.h"
#include "events.h"

#include <stdlib.h>
#include <sys/time.h>
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_log.h"

static const char *TAG = "clock";
static bool s_valid;
static bool s_sntp_started;

static const char *const WDAY[] = {"dom", "lun", "mar", "mié", "jue", "vie", "sáb"};
static const char *const MON[] = {"ene", "feb", "mar", "abr", "may", "jun",
                                  "jul", "ago", "sep", "oct", "nov", "dic"};

static void on_sync(struct timeval *tv)
{
    bool first = !s_valid;
    s_valid = true;
    ESP_LOGI(TAG, "Hora sincronizada por SNTP");
    if (first) {
        ui_post(EV_TIME_SYNCED, 0, 0, 0);
    }
}

void clock_set_tz(const char *posix_tz)
{
    setenv("TZ", (posix_tz && posix_tz[0]) ? posix_tz : "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
}

void clock_init(const char *posix_tz)
{
    clock_set_tz(posix_tz);
    /* Si venimos de un reinicio por software, el reloj interno conserva la hora */
    if (time(NULL) > 1735689600) { /* 1-ene-2025 */
        s_valid = true;
    }
}

void clock_start_sntp(void)
{
    if (s_sntp_started) {
        return;
    }
    s_sntp_started = true;
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(2,
                               ESP_SNTP_SERVER_LIST("pool.ntp.org", "time.google.com"));
    cfg.sync_cb = on_sync;
    esp_netif_sntp_init(&cfg);
    ESP_LOGI(TAG, "SNTP iniciado");
}

bool clock_is_valid(void)
{
    return s_valid;
}

void clock_set_epoch(time_t epoch)
{
    struct timeval tv = {.tv_sec = epoch, .tv_usec = 0};
    settimeofday(&tv, NULL);
    bool first = !s_valid;
    s_valid = true;
    if (first) {
        ui_post(EV_TIME_SYNCED, 0, 0, 0);
    }
}

time_t clock_now(void)
{
    return time(NULL);
}

void clock_local(struct tm *out)
{
    time_t t = time(NULL);
    localtime_r(&t, out);
}

/* Algoritmo "days from civil" de Howard Hinnant: fecha -> días desde 1970 */
int32_t clock_day_number(int y, int m, int d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

const char *clock_weekday_short(int wday)
{
    return (wday >= 0 && wday < 7) ? WDAY[wday] : "?";
}

const char *clock_month_short(int mon)
{
    return (mon >= 0 && mon < 12) ? MON[mon] : "?";
}
