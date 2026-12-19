/*
 * platform_sim.c  -  Simulator platform hooks
 */
#include "platform_hooks.h"
#include "tz_table.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "lvgl.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

static display_cfg_t s_display_cfg = {
    .brightness = 80,
    .timeout_s = 0,
    .auto_dim = false,
    .night_start_h = 22,
    .night_end_h = 7,
    .dim_brightness = 20,
    .night_clock = true,
    .night_tone = 0,
};
static wifi_status_t s_wifi_status = {
    .connected = true,
    .ssid = "Home network",
    .ip = "192.168.1.100",
    .rssi = -52,
    .mac = "02:00:00:00:00:01",
};

/* Clock: starts at the fixture moment (Sun 6 Dec 2026 11:08 local), real speed.
 *   SIM_TIME=HH:MM    start time
 *   SIM_WX=<theme>    without SIM_TIME: start at that theme's moment
 *   SIM_DAY=n         start n days later */
extern int mock_sim_wx_minute(void);

/* SIM_TZ=<id>: time zone, applied before the clock is read (default Europe/London) */
static char s_tz[40];
static void tz_apply(const char *id)
{
    const tz_zone_t *z = tz_find(id);
    if (!z) z = tz_find("Europe/London");
    snprintf(s_tz, sizeof(s_tz), "%s", z->id);
#ifdef _WIN32
    _putenv_s("TZ", z->posix);                                   /* the CRT ignores the rule part */
    _tzset();
#else
    setenv("TZ", z->posix, 1);
    tzset();
#endif
}
static void tz_boot(void)
{
    if (!s_tz[0]) tz_apply(getenv("SIM_TZ"));
}
void tz_cfg_load(char *id, size_t n)
{
    tz_boot();
    snprintf(id, n, "%s", s_tz);
}
void tz_cfg_save(const char *id) { tz_apply(id); }

time_t platform_time(void)
{
    static time_t start;
    static int64_t t_boot;
    if (!start) {
        tz_boot();
        struct tm tm = {0};
        tm.tm_year = 2026 - 1900; tm.tm_mon = 11; tm.tm_mday = 6;
        tm.tm_hour = 11; tm.tm_min = 8; tm.tm_isdst = -1;
        int hh, mm, wm = mock_sim_wx_minute();
        const char *st = getenv("SIM_TIME");
        if (st && sscanf(st, "%d:%d", &hh, &mm) == 2 && hh >= 0 && hh < 24 && mm >= 0 && mm < 60) {
            tm.tm_hour = hh; tm.tm_min = mm;
        } else if (wm >= 0) {
            tm.tm_hour = wm / 60; tm.tm_min = wm % 60;
        }
        const char *sd = getenv("SIM_DAY");
        if (sd) tm.tm_mday += atoi(sd);
        start = mktime(&tm);
        t_boot = esp_timer_get_time();
    }
    return start + (time_t)((esp_timer_get_time() - t_boot) / 1000000);
}

/* Wi-Fi mock (answers after a delay).
 *   SIM_WIFI=off        start disconnected
 *   SIM_WIFI=fail       every connect fails (no IP)
 *   SIM_WIFI_PASS=x     only that password works (default: any of 8+ characters)
 *   SIM_WIFI_SCAN=fail|empty   a failed / empty scan */
#define SIM_SCAN_MS 2000
#define SIM_CONNECT_MS 2500

static const wifi_ap_t s_aps[] = {
    {.ssid = "Home network", .rssi = -52, .secure = true},
    {.ssid = "Guest network", .rssi = -61, .secure = true},
    {.ssid = "Upstairs", .rssi = -66, .secure = true},
    {.ssid = "Open network", .rssi = -71, .secure = false},
    {.ssid = "Neighbour 2.4G", .rssi = -78, .secure = true},
    {.ssid = "Printer-DIRECT", .rssi = -83, .secure = true},
    {.ssid = "Garden", .rssi = -88, .secure = false},
    {.ssid = "Home network", .rssi = -80, .secure = true},   /* a second AP of the same network */
};
#define N_APS (int)(sizeof(s_aps) / sizeof(s_aps[0]))

static const char *sim_env(const char *k, const char *v)
{
    const char *e = getenv(k);
    return e && strcmp(e, v) == 0 ? e : NULL;
}

/* ---------------------------------------------------------------- first boot
 * SIM_FIRSTBOOT=1: a new display (no Wi-Fi, keys or place; the clock syncs 2 s after Wi-Fi) */
static int64_t ms_now(void) { return esp_timer_get_time() / 1000; }
bool sim_firstboot(void) { return sim_env("SIM_FIRSTBOOT", "1") != NULL; }
static bool s_setup_done_set;
bool setup_done(void) { return !sim_firstboot() || s_setup_done_set; }
void setup_set_done(void) { s_setup_done_set = true; }

static int64_t s_wifi_up_ms;                                     /* when Wi-Fi came up, 0 = down */
static void wifi_init(void)
{
    static bool init;
    if (init) return;
    init = true;
    if (sim_env("SIM_WIFI", "off") || sim_firstboot()) s_wifi_status.connected = false, s_wifi_status.ssid[0] = 0, s_wifi_status.ip[0] = 0;
    if (s_wifi_status.connected) s_wifi_up_ms = ms_now() - 60000;
}

bool platform_time_synced(void)
{
    static bool synced;
    wifi_init();
    if (!synced) synced = !sim_firstboot() || (s_wifi_up_ms && ms_now() - s_wifi_up_ms >= 2000);
    return synced;
}
const char *platform_time_server(void) { return "pool.ntp.org"; }

/* SIM_BUSY=1: the data layer looks busy for 2 s of every 10 (the status-bar spinner) */
bool data_busy(void)
{
    const char *b = getenv("SIM_BUSY");
    return b && *b == '1' && (lv_tick_get() / 1000) % 10 < 2;
}

void wifi_get_status(wifi_status_t *out)
{
    wifi_init();
    *out = s_wifi_status;
}

static struct { wifi_scan_cb_t cb; void *user; } s_scan;
static void scan_done(lv_timer_t *t)
{
    (void)t;
    wifi_ap_t l[N_APS];
    memcpy(l, s_aps, sizeof(l));
    for (int i = 0; i < N_APS; i++) l[i].rssi = (int8_t)(l[i].rssi + rand() % 7 - 3);
    if (s_wifi_status.connected) for (int i = 0; i < N_APS; i++)
        if (!strcmp(l[i].ssid, s_wifi_status.ssid)) { s_wifi_status.rssi = l[i].rssi; break; }
    const int n = sim_env("SIM_WIFI_SCAN", "fail") ? -1 : sim_env("SIM_WIFI_SCAN", "empty") ? 0 : N_APS;
    s_scan.cb(l, n, s_scan.user);
}

esp_err_t wifi_scan_async(wifi_scan_cb_t cb, void *user)
{
    s_scan.cb = cb; s_scan.user = user;
    lv_timer_set_repeat_count(lv_timer_create(scan_done, SIM_SCAN_MS, NULL), 1);
    return ESP_OK;
}

static struct { char ssid[33], pass[65]; wifi_connect_cb_t cb; void *user; } s_conn;
static void connect_done(lv_timer_t *t)
{
    (void)t;
    const wifi_ap_t *ap = NULL;
    for (int i = 0; i < N_APS; i++) if (!strcmp(s_aps[i].ssid, s_conn.ssid)) { ap = &s_aps[i]; break; }
    const char *want = getenv("SIM_WIFI_PASS");
    wifi_result_t r = WIFI_CONNECTED;
    if (!ap) r = WIFI_ERR_NO_AP;
    else if (sim_env("SIM_WIFI", "fail")) r = WIFI_ERR_FAILED;
    else if (ap->secure && (strlen(s_conn.pass) < 8 || (want && strcmp(want, s_conn.pass)))) r = WIFI_ERR_AUTH;
    if (r == WIFI_CONNECTED) {                 /* on failure the old network stays */
        if (!s_wifi_status.connected) s_wifi_up_ms = ms_now();
        s_wifi_status.connected = true;
        snprintf(s_wifi_status.ssid, sizeof(s_wifi_status.ssid), "%s", ap->ssid);
        snprintf(s_wifi_status.ip, sizeof(s_wifi_status.ip), "192.168.1.%d", 100 + (int)(ap - s_aps));
        s_wifi_status.rssi = ap->rssi;
    }
    s_conn.cb(r, s_conn.user);
}

esp_err_t wifi_connect_async(const char *ssid, const char *password, wifi_connect_cb_t cb, void *user)
{
    snprintf(s_conn.ssid, sizeof(s_conn.ssid), "%s", ssid);
    snprintf(s_conn.pass, sizeof(s_conn.pass), "%s", password ? password : "");
    s_conn.cb = cb; s_conn.user = user;
    lv_timer_set_repeat_count(lv_timer_create(connect_done, SIM_CONNECT_MS, NULL), 1);
    return ESP_OK;
}

esp_err_t wifi_forget(void)
{
    s_wifi_status.connected = false;
    s_wifi_status.ssid[0] = 0;
    s_wifi_status.ip[0] = 0;
    s_wifi_status.rssi = 0;
    s_wifi_up_ms = 0;
    return ESP_OK;
}

/* SIM_UNITS=us|uk: start in imperial (US: °F mph inHg in 12 h; UK: °C mph hPa mm 24 h) */
static units_cfg_t s_units;
void units_cfg_load(units_cfg_t *out)
{
    static bool init;
    if (!init) {
        init = true;
        const char *e = getenv("SIM_UNITS");
        if (e && !strcmp(e, "us")) s_units = (units_cfg_t){UNIT_TEMP_F, UNIT_WIND_MPH, UNIT_PRESS_INHG, UNIT_RAIN_IN, true};
        else if (e && !strcmp(e, "uk")) s_units = (units_cfg_t){UNIT_TEMP_C, UNIT_WIND_MPH, UNIT_PRESS_HPA, UNIT_RAIN_MM, false};
    }
    *out = s_units;
}
void units_cfg_save(const units_cfg_t *cfg) { s_units = *cfg; }

/* Keys mock.
 *   SIM_KEYS=none|influx                  saved at start (default influx, none on first boot)
 *   SIM_KEYS_SD=ok|nocard|nofile|invalid  SD import result (default nofile, ok on first boot) */
static uint8_t keys_mask(void)
{
    static int mask = -1;
    if (mask < 0) {
        const char *e = getenv("SIM_KEYS");
        if (!e) mask = sim_firstboot() ? 0 : 1;
        else mask = !strcmp(e, "influx") || !strcmp(e, "all") ? 1 : 0;
    }
    return (uint8_t)mask;
}
static uint8_t s_keys_added;
bool keys_saved(key_id_t k) { return ((keys_mask() | s_keys_added) >> k) & 1; }

/* first boot: 0 waiting for Wi-Fi / clock / key, 1 connecting, 2 connected (database), 3 data in */
int sim_source(const char *src)
{
    if (!sim_firstboot()) return 3;
    const bool db = !strcmp(src, "db");
    static int64_t since[2];
    static bool in[2];
    if (in[db]) return 3;
    wifi_status_t w;
    wifi_get_status(&w);
    location_t loc;
    if (!w.connected || !platform_time_synced() || (db ? !keys_saved(KEY_INFLUX) : !location_cfg_load(&loc))) { since[db] = 0; return 0; }
    if (!since[db]) since[db] = ms_now();
    const int64_t t = ms_now() - since[db];
    if (db) {
        if (t < 1500) return 1;
        if (t < 3500) return 2;
    } else if (t < 3000) return 1;
    in[db] = true;
    return 3;
}

/* ---------------------------------------------------------------- location
 *   SIM_LOCATION=none    start without a place
 *   SIM_LOC_MS=n         search delay (default 700 ms); try "london" (4 results)
 *   SIM_LOC_SEARCH=fail  the search fails */
static const location_t s_places[] = {
    {"London", "Greater London", "England", "United Kingdom", "Europe/London", 51.50853, -0.12574},
    {"London", "Middlesex County", "Ontario", "Canada", "America/Toronto", 42.98339, -81.23304},
    {"London", "Madison", "Ohio", "United States", "America/New_York", 39.88645, -83.44825},
    {"London", "Laurel", "Kentucky", "United States", "America/New_York", 37.12898, -84.08326},
};
#define N_PLACES (int)(sizeof(s_places) / sizeof(s_places[0]))
static location_t s_loc;
static int s_loc_set = -1;                                       /* -1: not read yet */

bool location_cfg_load(location_t *out)
{
    if (s_loc_set < 0) {
        s_loc_set = !sim_firstboot() && !sim_env("SIM_LOCATION", "none");
        if (s_loc_set) s_loc = s_places[0];                      /* London: the fixture's place */
    }
    if (out) *out = s_loc;
    return s_loc_set > 0;
}
void location_cfg_save(const location_t *loc)
{
    location_cfg_load(NULL);
    s_loc = *loc;
    s_loc_set = 1;
}

static struct { location_search_cb_t cb; void *user; char q[64]; } s_ls;
static void loc_search_done(lv_timer_t *t)
{
    (void)t;
    if (sim_env("SIM_LOC_SEARCH", "fail")) { s_ls.cb(NULL, -1, s_ls.user); return; }
    location_t l[LOC_RESULTS_MAX];
    int n = 0;
    const size_t k = strlen(s_ls.q);
    for (int i = 0; i < N_PLACES && n < LOC_RESULTS_MAX; i++) {
        bool m = k > 0;
        for (size_t j = 0; j < k && m; j++)
            m = s_places[i].name[j] && tolower((unsigned char)s_places[i].name[j]) == tolower((unsigned char)s_ls.q[j]);
        if (m) l[n++] = s_places[i];
    }
    s_ls.cb(l, n, s_ls.user);
}
esp_err_t location_search_async(const char *query, location_search_cb_t cb, void *user)
{
    wifi_status_t w;
    wifi_get_status(&w);
    if (!w.connected) return ESP_ERR_INVALID_STATE;
    s_ls.cb = cb; s_ls.user = user;
    snprintf(s_ls.q, sizeof(s_ls.q), "%s", query);
    const char *ms = getenv("SIM_LOC_MS");
    lv_timer_set_repeat_count(lv_timer_create(loc_search_done, ms && atoi(ms) > 0 ? (uint32_t)atoi(ms) : 700, NULL), 1);
    return ESP_OK;
}

const char *keys_sd_path(void) { return "secrets.txt"; }

static struct { keys_sd_cb_t cb; void *user; } s_sd;
static void sd_done(lv_timer_t *t)
{
    (void)t;
    const char *e = getenv("SIM_KEYS_SD");
    if (!e && sim_firstboot()) e = "ok";
    keys_sd_result_t r = !e ? KEYS_SD_NO_FILE : !strcmp(e, "ok") ? KEYS_SD_OK : !strcmp(e, "nocard") ? KEYS_SD_NO_CARD
                       : !strcmp(e, "invalid") ? KEYS_SD_INVALID : KEYS_SD_NO_FILE;
    if (r == KEYS_SD_OK) s_keys_added = 1u << KEY_INFLUX;
    s_sd.cb(r, r == KEYS_SD_OK ? 1u << KEY_INFLUX : 0, s_sd.user);
}

esp_err_t keys_sd_import(keys_sd_cb_t cb, void *user)
{
    s_sd.cb = cb; s_sd.user = user;
    lv_timer_set_repeat_count(lv_timer_create(sd_done, 900, NULL), 1);
    return ESP_OK;
}

esp_err_t keys_portal_start(keys_portal_t *out, keys_portal_cb_t cb, void *user)
{
    (void)cb; (void)user;                       /* the mock never receives anything */
    if (!s_wifi_status.connected) return ESP_ERR_INVALID_STATE;
    snprintf(out->qr, sizeof(out->qr), "http://%s/keys?c=483921", s_wifi_status.ip);
    snprintf(out->url, sizeof(out->url), "%s/keys", s_wifi_status.ip);
    snprintf(out->code, sizeof(out->code), "483 921");
    out->open_s = 300;
    return ESP_OK;
}

void keys_portal_stop(void) {}

/* Your week: Mon-Fri work, 08:30 / 17:30, laundry 09:00-15:00. SIM_WEEK=all|none: every day / no day at work */
static week_cfg_t s_week = {0x3E, 510, 1050, 540, 900, 0};
void week_cfg_load(week_cfg_t *out)
{
    static bool init;
    if (!init) {
        init = true;
        const char *e = getenv("SIM_WEEK");
        if (e && !strcmp(e, "all")) s_week.work_days = 0x7F;
        if (e && !strcmp(e, "none")) s_week.work_days = 0;
    }
    *out = s_week;
}
void week_cfg_save(const week_cfg_t *cfg) { s_week = *cfg; }

void display_cfg_load(display_cfg_t *out)
{
    *out = s_display_cfg;
}

void display_cfg_save(const display_cfg_t *cfg)
{
    s_display_cfg = *cfg;
}

void display_set_backlight(uint8_t percent)
{
    (void)percent;
}

int storage_get_info(storage_info_t *out, int max)
{
    if (max < 1) return 0;
    snprintf(out[0].name, sizeof(out[0].name), "PC storage");
    out[0].total = 512u * 1024u * 1024u;
    out[0].used = 96u * 1024u * 1024u;
    return 1;
}

const char *esp_get_idf_version(void)
{
    return "Not running on ESP-IDF";
}

void esp_chip_info(esp_chip_info_t *info)
{
    info->revision = 0;
    info->cores = 1;
}

size_t heap_caps_get_total_size(unsigned caps)
{
    return caps == MALLOC_CAP_SPIRAM ? 64u * 1024u * 1024u : 8u * 1024u * 1024u;
}

size_t heap_caps_get_free_size(unsigned caps)
{
    return caps == MALLOC_CAP_SPIRAM ? 48u * 1024u * 1024u : 6u * 1024u * 1024u;
}

esp_err_t esp_flash_get_size(void *chip, uint32_t *size)
{
    (void)chip;
    *size = 16u * 1024u * 1024u;
    return ESP_OK;
}

int64_t esp_timer_get_time(void)
{
#ifdef _WIN32
    return (int64_t)GetTickCount64() * 1000;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000000 + now.tv_nsec / 1000;
#endif
}

const esp_app_desc_t *esp_app_get_description(void)
{
    static const esp_app_desc_t description = {
        .version = "1.2.0",
        .project_name = "Helia",
        .date = __DATE__,
        .time = __TIME__,
    };
    return &description;
}

/* ---------------------------------------------------------------- system (logs only) */
void platform_restart(void) { LV_LOG_USER("platform_restart: the display would restart now"); }
void platform_factory_reset(void) { LV_LOG_USER("platform_factory_reset: NVS would be erased, then setup"); }

/* Firmware update mock (1.2.0 > 1.3.0; last update 1.1.4, three days ago).
 *   SIM_OTA=run             from 2 s in: download 12 s, check 2 s, restart
 *   SIM_OTA=fail|bad        the download stops at 62 % / the check fails
 *   SIM_OTA=<0..100>        held downloading at that percent
 *   SIM_OTA=verify|restart  held at that stage */
#define OTA_BYTES 8178892u
static bool s_ota_dismissed;
void ota_get_status(ota_status_t *o)
{
    memset(o, 0, sizeof(*o));
    o->state = OTA_IDLE;
    snprintf(o->cur_version, sizeof(o->cur_version), "%s", esp_app_get_description()->version);
    o->last_at = platform_time() - 3 * 86400;
    snprintf(o->last_from, sizeof(o->last_from), "1.1.4");
    o->percent = -1;
    const char *e = getenv("SIM_OTA");
    if (!e || !*e || s_ota_dismissed) return;
    snprintf(o->new_version, sizeof(o->new_version), "1.3.0");
    o->total = OTA_BYTES;
    if (isdigit((unsigned char)e[0])) {
        int p = atoi(e);
        p = p < 0 ? 0 : p > 100 ? 100 : p;
        o->state = OTA_DOWNLOADING;
        o->percent = (int8_t)p;
        o->done = (uint32_t)((uint64_t)OTA_BYTES * (uint32_t)p / 100u);
        return;
    }
    if (!strcmp(e, "verify")) { o->state = OTA_VERIFYING; o->done = OTA_BYTES; return; }
    if (!strcmp(e, "restart")) { o->state = OTA_RESTARTING; o->percent = 100; o->done = OTA_BYTES; return; }
    const double t = (double)ms_now() / 1000.0 - 2.0;
    if (t < 0) { memset(o->new_version, 0, sizeof(o->new_version)); o->total = 0; return; }
    const double dl = t / 12.0;
    if (!strcmp(e, "fail") && dl >= 0.62) {
        o->state = OTA_FAILED;
        o->percent = 62;
        o->done = (uint32_t)(OTA_BYTES * 0.62);
        snprintf(o->error, sizeof(o->error), "Download stopped at 62 %%: the connection was lost.");
    } else if (dl < 1) {
        o->state = OTA_DOWNLOADING;
        o->percent = (int8_t)(dl * 100);
        o->done = (uint32_t)(OTA_BYTES * dl);
    } else if (t < 14) {
        o->state = OTA_VERIFYING;
        o->done = OTA_BYTES;
    } else if (!strcmp(e, "bad")) {
        o->state = OTA_FAILED;
        o->percent = 100;
        o->done = OTA_BYTES;
        snprintf(o->error, sizeof(o->error), "The check failed: the update's signature is not valid.");
    } else {
        o->state = OTA_RESTARTING;
        o->percent = 100;
        o->done = OTA_BYTES;
    }
}
void ota_dismiss(void) { s_ota_dismissed = true; }
