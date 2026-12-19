/*
 * ui_settings_about.c  -  Settings > About
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "platform_hooks.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include <stdio.h>
#include <string.h>

#define TOP_Y 112
#define ITEM_H 56
#define COL_W 400

typedef enum {
    A_FW, A_BUILT, A_LAST, A_UPTIME, A_PLACE,
    A_WIFI, A_IP, A_MAC,
    A_CHIP, A_IDF, A_MEM, A_STORE,
    A_COUNT
} item_t;
static const char *const KEY[A_COUNT] = {
    "Firmware", "Built", "Last update", "Running for", "Location",
    "Wi-Fi", "IP address", "MAC address",
    "Chip", "ESP-IDF", "Free memory", "Storage",
};

static struct { lv_obj_t *v[A_COUNT]; } A;

static lv_obj_t *heading(lv_obj_t *p, const char *t, int32_t x, int32_t y)
{
    lv_obj_t *l = ui_label(p, t, UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(l, x, y);
    return l;
}

static void items(lv_obj_t *p, int32_t x, int32_t y, int32_t w, int from, int to)
{
    lv_obj_t *c = ui_col(p, 14, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(c, x, y);
    for (int k = from; k <= to; k++) {
        lv_obj_t *g = ui_col(c, 2, LV_FLEX_ALIGN_START);
        ui_label(g, KEY[k], UI_W500, 16, UI_WHITE, UI_OPA_T2);
        A.v[k] = ui_label(g, "", UI_W600, 19, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_width(A.v[k], w);
        lv_label_set_long_mode(A.v[k], LV_LABEL_LONG_MODE_DOTS);
    }
}

static void hairline(lv_obj_t *p, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *l = ui_card(p, x, y, w, h, 38, 0);
    lv_obj_set_style_bg_color(l, lv_color_white(), 0);
}

void ui_about_build(lv_obj_t *p, int32_t pad, int32_t w, int32_t h)
{
    (void)h;
    const int32_t x2 = pad + COL_W + 48;
    heading(p, "This display", pad, TOP_Y);
    items(p, pad, TOP_Y + 44, COL_W, A_FW, A_PLACE);
    heading(p, "Network", x2, TOP_Y);
    items(p, x2, TOP_Y + 44, w - pad - x2, A_WIFI, A_MAC);
    hairline(p, pad + COL_W + 24, TOP_Y + 6, 1, 44 + 5 * ITEM_H - 12);

    const int32_t y3 = TOP_Y + 44 + 5 * ITEM_H + 16;
    hairline(p, pad, y3, w - 2 * pad, 1);
    heading(p, "Hardware", pad, y3 + 24);
    items(p, pad, y3 + 68, COL_W, A_CHIP, A_IDF);
    items(p, x2, y3 + 68, w - pad - x2, A_MEM, A_STORE);
}

static void mb(size_t bytes, char *b, size_t n)
{
    const double m = (double)bytes / (1024.0 * 1024.0);
    if (m >= 10) snprintf(b, n, "%.0f MB", m);
    else snprintf(b, n, "%.1f MB", m);
}

/* __DATE__ "Jan  1 2025", __TIME__ "14:05:09" -> "1 Jan 2025, 14:05" */
static void build_date(const char *date, const char *time, char *b, size_t n)
{
    char mon[4] = "";
    int day = 0, year = 0, h = -1, m = 0;
    if (sscanf(date, "%3s %d %d", mon, &day, &year) != 3 || sscanf(time, "%d:%d", &h, &m) != 2) {
        snprintf(b, n, "%s, %s", date, time);
        return;
    }
    if (units_get()->clock_12h)
        snprintf(b, n, "%d %s %d, %02d:%02d %s", day, mon, year, (h + 11) % 12 + 1, m, h < 12 ? "AM" : "PM");
    else
        snprintf(b, n, "%d %s %d, %02d:%02d", day, mon, year, h, m);
}

void ui_about_update(const ui_state_t *s)
{
    (void)s;
    if (!A.v[A_FW]) return;
    char b[96], x[24], y[24];

    const esp_app_desc_t *d = esp_app_get_description();
    lv_label_set_text(A.v[A_FW], d->version);
    build_date(d->date, d->time, b, sizeof(b));
    lv_label_set_text(A.v[A_BUILT], b);
    ota_status_t o;
    ota_get_status(&o);
    if (o.last_at > 0) {
        static const char *const MON[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        struct tm tm;
        ui_local(o.last_at, &tm);
        snprintf(b, sizeof(b), "%d %s %d%s%s", tm.tm_mday, MON[tm.tm_mon], tm.tm_year + 1900, o.last_from[0] ? ", from " : "", o.last_from);
        lv_label_set_text(A.v[A_LAST], b);
    } else lv_label_set_text(A.v[A_LAST], "None yet");

    const long long up = esp_timer_get_time() / 1000000;            /* s */
    if (up < 3600) snprintf(b, sizeof(b), "%lld min", up / 60);
    else if (up < 86400) snprintf(b, sizeof(b), "%lld h %lld min", up / 3600, up / 60 % 60);
    else snprintf(b, sizeof(b), "%lld days %lld h", up / 86400, up / 3600 % 24);
    lv_label_set_text(A.v[A_UPTIME], b);
    location_t loc;
    if (!location_cfg_load(&loc)) lv_label_set_text(A.v[A_PLACE], "Not set");
    else if (loc.name[0]) {
        snprintf(b, sizeof(b), "%s%s%s", loc.name, loc.region[0] ? ", " : "", loc.region);
        lv_label_set_text(A.v[A_PLACE], b);
    } else lv_label_set_text_fmt(A.v[A_PLACE], "%.2f, %.2f", loc.lat, loc.lon);

    wifi_status_t w;
    wifi_get_status(&w);
    lv_label_set_text(A.v[A_WIFI], w.connected ? w.ssid : "Not connected");
    lv_label_set_text(A.v[A_IP], w.connected && w.ip[0] ? w.ip : "--");
    lv_label_set_text(A.v[A_MAC], w.mac[0] ? w.mac : "--");

    esp_chip_info_t ci;
    esp_chip_info(&ci);
    snprintf(b, sizeof(b), "%s, revision %d, %d core%s", CONFIG_IDF_TARGET, ci.revision, ci.cores, ci.cores == 1 ? "" : "s");
    lv_label_set_text(A.v[A_CHIP], b);
    lv_label_set_text(A.v[A_IDF], esp_get_idf_version());

    mb(heap_caps_get_free_size(MALLOC_CAP_INTERNAL), x, sizeof(x));
    mb(heap_caps_get_free_size(MALLOC_CAP_SPIRAM), y, sizeof(y));
    snprintf(b, sizeof(b), "%s internal, %s PSRAM", x, y);
    lv_label_set_text(A.v[A_MEM], b);

    storage_info_t st[3];
    const int n = storage_get_info(st, 3);
    b[0] = 0;
    for (int i = 0; i < n; i++) {
        mb((size_t)(st[i].total - st[i].used), x, sizeof(x));
        mb((size_t)st[i].total, y, sizeof(y));
        size_t l = strlen(b);
        snprintf(b + l, sizeof(b) - l, "%s%s: %s free of %s", i ? ", " : "", st[i].name, x, y);
    }
    lv_label_set_text(A.v[A_STORE], n ? b : "--");
}
