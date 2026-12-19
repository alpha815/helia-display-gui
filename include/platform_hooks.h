/*
 * platform_hooks.h  -  Board services the GUI needs
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include "esp_err.h"
#include "units.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Clock ----
 * Local wall-clock time (SNTP-synced time() on the device). */
time_t platform_time(void);
/* false until SNTP (or an RTC) has set the time; clocks show "--:--" until then */
bool        platform_time_synced(void);
const char *platform_time_server(void);           /* shown while syncing: "pool.ntp.org" */

/* ---- Data layer activity ----
 * true while the data layer talks to a server (status-bar spinner); any task may set it. */
bool data_busy(void);

/* ---- First start ----
 * Until setup_done() (an NVS flag) the GUI runs the setup flow before Home. */
bool setup_done(void);
void setup_set_done(void);

/* ---- Wi-Fi ---- */
typedef struct {
    bool   connected;
    char   ssid[33];
    char   ip[16];
    int8_t rssi;
    char   mac[18];
} wifi_status_t;

typedef struct { char ssid[33]; int8_t rssi; bool secure; } wifi_ap_t;
/* list valid during the call only; n < 0 = the scan failed. Called from the Wi-Fi task */
typedef void (*wifi_scan_cb_t)(const wifi_ap_t *list, int n, void *user);

typedef enum {
    WIFI_CONNECTED,          /* associated and got an IP */
    WIFI_ERR_AUTH,           /* wrong password (WIFI_REASON_AUTH_FAIL / 4WAY_HANDSHAKE_TIMEOUT ...) */
    WIFI_ERR_NO_AP,          /* the network was not found */
    WIFI_ERR_FAILED,         /* anything else: no IP, timeout */
} wifi_result_t;
typedef void (*wifi_connect_cb_t)(wifi_result_t res, void *user);       /* from the Wi-Fi task */

void      wifi_get_status(wifi_status_t *out);
esp_err_t wifi_scan_async(wifi_scan_cb_t cb, void *user);
/* password NULL or "" for an open network; credentials are saved only on success, else the
 * previous network is reconnected. The GUI gives up after 30 s. */
esp_err_t wifi_connect_async(const char *ssid, const char *password, wifi_connect_cb_t cb, void *user);
/* disconnect and erase the saved credentials */
esp_err_t wifi_forget(void);

/* ---- Display ---- */
typedef struct {
    uint8_t  brightness;       /* 5..100 % */
    uint16_t timeout_s;        /* 0 = never turn screen off */
    bool     auto_dim;         /* dim during night window */
    uint8_t  night_start_h;    /* 0..23 */
    uint8_t  night_end_h;      /* 0..23 (may be < start: wraps midnight) */
    uint8_t  dim_brightness;   /* 1..50 % */
    bool     night_clock;      /* show the night clock in the night window */
    uint8_t  night_tone;       /* night clock colour: 0 amber, 1 red */
} display_cfg_t;

/* screen off / wake is the firmware's: backlight off after timeout_s, the waking touch is swallowed */
void display_cfg_load(display_cfg_t *out);          /* NVS, with defaults on first boot */
void display_cfg_save(const display_cfg_t *cfg);
void display_set_backlight(uint8_t percent);        /* 0 = off */

/* ---- Units (Settings > Units) ---- */
void units_cfg_load(units_cfg_t *out);              /* NVS; default metric, 24 h */
void units_cfg_save(const units_cfg_t *cfg);

/* ---- Time zone (Settings > Units) ----
 * A tz_table.h id ("Europe/London"), applied at boot with
 *   setenv("TZ", tz_find(id)->posix, 1); tzset();
 * tz_cfg_save() stores and applies at once; an unknown id reads back as the default. */
void tz_cfg_load(char *id, size_t n);
void tz_cfg_save(const char *id);

/* ---- Your week ----
 * The schedule "For your day" plans around. Times are minutes after local midnight; swap_day
 * flips one date between work day and day off. */
typedef struct {
    uint8_t  work_days;        /* bit 0 = Sunday .. bit 6 = Saturday (struct tm tm_wday) */
    uint16_t leave_min;        /* leave for work, 510 = 08:30 */
    uint16_t home_min;         /* home again, 1050 = 17:30; the plan then moves to the next day */
    uint16_t laundry_from_min; /* laundry out, 540 = 09:00 */
    uint16_t laundry_to_min;   /* laundry in, 900 = 15:00 */
    uint32_t swap_day;         /* yyyymmdd whose work/off type is flipped, 0 = none */
} week_cfg_t;
void week_cfg_load(week_cfg_t *out);                /* default Mon-Fri, 08:30-17:30, laundry 09:00-15:00 */
void week_cfg_save(const week_cfg_t *cfg);

/* ---- Location (Settings > Location) ----
 * The place the forecast, sun times and area air are for: a name search (Open-Meteo geocoding)
 * or typed coordinates. location_cfg_save() stores it and makes the weather client refetch. */
#define LOC_RESULTS_MAX 8
typedef struct {
    char   name[48];        /* "London"; "" for typed coordinates */
    char   district[48];    /* admin2, "Greater London" ("" if none) */
    char   region[48];      /* admin1, "England" */
    char   country[40];     /* "United Kingdom" */
    char   tz[40];          /* IANA zone, "Europe/London" ("" = unknown) */
    double lat, lon;        /* degrees, north and east positive */
} location_t;
bool location_cfg_load(location_t *out);              /* false: none chosen yet (first start) */
void location_cfg_save(const location_t *loc);
/* list valid during the call only, at most LOC_RESULTS_MAX; n < 0 = the search failed.
 * Called from a firmware task. */
typedef void (*location_search_cb_t)(const location_t *list, int n, void *user);
/* ESP_ERR_INVALID_STATE: no network */
esp_err_t location_search_async(const char *query, location_search_cb_t cb, void *user);

/* ---- Keys (the InfluxDB token) ----
 * Kept by the firmware in encrypted NVS; the GUI only learns whether each key is saved.
 * keys_sd_import() reads the keys file from the SD card; keys_portal_start() opens a
 * write-only page on the display's web server. Callbacks come from a firmware task. */
typedef enum { KEY_INFLUX, KEY_COUNT } key_id_t;                   /* bit (1 << id) in masks */
bool        keys_saved(key_id_t k);
const char *keys_sd_path(void);                                    /* shown as the hint, e.g. "secrets.txt" */

typedef enum { KEYS_SD_OK, KEYS_SD_NO_CARD, KEYS_SD_NO_FILE, KEYS_SD_INVALID } keys_sd_result_t;
typedef void (*keys_sd_cb_t)(keys_sd_result_t res, uint8_t imported_mask, void *user);
esp_err_t keys_sd_import(keys_sd_cb_t cb, void *user);

typedef struct {
    char     qr[160];          /* QR payload, e.g. "http://192.168.1.42/keys?c=483921" */
    char     url[64];          /* typed by hand instead: "192.168.1.42/keys" */
    char     code[12];         /* pairing code, "483 921" */
    uint16_t open_s;           /* the page closes itself after this */
} keys_portal_t;
typedef enum { KEYS_PORTAL_RECEIVED, KEYS_PORTAL_CLOSED } keys_portal_ev_t;   /* CLOSED: timed out */
typedef void (*keys_portal_cb_t)(keys_portal_ev_t ev, uint8_t received_mask, void *user);
/* ESP_ERR_INVALID_STATE: no network (the page needs Wi-Fi) */
esp_err_t keys_portal_start(keys_portal_t *out, keys_portal_cb_t cb, void *user);
void      keys_portal_stop(void);

/* ---- System (Settings > System) ----
 * Called from the LVGL thread; neither returns on the device. */
void platform_restart(void);         /* esp_restart(); settings, keys and the place stay */
void platform_factory_reset(void);   /* erase NVS and restart into setup; InfluxDB data stays */

/* ---- Firmware update ----
 * The firmware runs the update; the GUI polls ota_get_status() and shows the update screen
 * while state is not OTA_IDLE. ota_dismiss() clears OTA_FAILED. last_*: 0 / "" if none. */
typedef enum { OTA_IDLE, OTA_DOWNLOADING, OTA_VERIFYING, OTA_RESTARTING, OTA_FAILED } ota_state_t;
typedef struct {
    ota_state_t state;
    char        cur_version[32];    /* running now, e.g. "1.2.0" */
    char        new_version[32];    /* being installed, "" if not known yet */
    int8_t      percent;            /* 0..100, -1 = unknown */
    uint32_t    done, total;        /* bytes; total 0 = unknown */
    char        error[96];          /* OTA_FAILED: "Download stopped: connection lost" */
    time_t      last_at;            /* when the last update was installed */
    char        last_from[32];      /* the version it replaced */
} ota_status_t;
void ota_get_status(ota_status_t *out);
void ota_dismiss(void);

/* ---- Storage (About page) ---- */
typedef struct { char name[16]; uint64_t total, used; } storage_info_t;
int storage_get_info(storage_info_t *out, int max); /* returns count, e.g. "LittleFS", "SD card" */

#ifdef __cplusplus
}
#endif
