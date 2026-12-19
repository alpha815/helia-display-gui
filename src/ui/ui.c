/*
 * ui.c  -  Screen shell, pages and data refresh
 */
#include "ui_env.h"
#include "ui_series.h"
#include "ui.h"
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_sky.h"
#include "ui_life.h"
#include "ui_notify.h"
#include "ui_comp.h"
#include "ui_detail.h"
#include "ui_night.h"
#include "ui_update.h"
#include "ui_boot.h"
#include "platform_hooks.h"
#include "esp_timer.h"
#include "lvgl_private.h"   /* UI_BENCH: the draw unit and task internals */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REFRESH_MS 30000
#define AMPM_LIFT 8                     /* lifts the AM / PM onto the clock digits' baseline */

static struct {
    lv_draw_buf_t *sky_buf;
    lv_obj_t *sky, *tv, *tiles[UI_PAGES];
    lv_obj_t *clock, *ampm, *dots[UI_PAGES], *dots_row;   /* dots: the content pages; none on Settings */
    lv_obj_t *status;            /* the global status cluster (chips, wifi, sync, clock, gear) */
    lv_obj_t *wifi;                  /* status-bar Wi-Fi: signal level, or crossed out */
    lv_obj_t *sync, *spin, *result;  /* sync icon; while refreshing a spinner, then a tick or "!" */
    ui_state_t st;
    int page;
} U;

/* ---------------------------------------------------------------- helpers */
static void life_pause(bool pause) { ui_life_pause(pause || ui_night_shown() || ui_update_shown()); }   /* rests under covers */

void ui_local(time_t t, struct tm *out)
{
#ifdef _WIN32
    localtime_s(out, &t);
#else
    localtime_r(&t, out);
#endif
}

/* the clock follows Settings > Units: "14:30" or "02:30 PM" (hours keep their leading zero) */
void ui_fmt_hm(time_t t, char *buf, size_t n)
{
    if (!platform_time_synced() || !t) { snprintf(buf, n, "--:--"); return; }   /* no clock / no time yet */
    struct tm tm;
    ui_local(t, &tm);
    if (!units_get()->clock_12h) snprintf(buf, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
    else snprintf(buf, n, "%02d:%02d %s", (tm.tm_hour + 11) % 12 + 1, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
}

/* the big clocks (status bar, night clock): the digits only, "14:30" or "02:30"; their AM / PM
 * is a smaller label beside them (ui_fmt_ampm) */
void ui_fmt_clock(time_t t, char *buf, size_t n)
{
    if (!platform_time_synced()) { snprintf(buf, n, "--:--"); return; }
    struct tm tm;
    ui_local(t, &tm);
    if (!units_get()->clock_12h) snprintf(buf, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
    else snprintf(buf, n, "%02d:%02d", (tm.tm_hour + 11) % 12 + 1, tm.tm_min);
}

/* "AM" / "PM" on a 12-hour clock, "" on a 24-hour one */
const char *ui_fmt_ampm(time_t t)
{
    if (!units_get()->clock_12h || !platform_time_synced()) return "";
    struct tm tm;
    ui_local(t, &tm);
    return tm.tm_hour < 12 ? "AM" : "PM";
}

/* a whole hour: "22:00" or "10 PM", "03 PM" */
void ui_fmt_hour(int h, char *buf, size_t n)
{
    h = ((h % 24) + 24) % 24;
    if (!units_get()->clock_12h) snprintf(buf, n, "%02d:00", h);
    else snprintf(buf, n, "%02d %s", (h + 11) % 12 + 1, h < 12 ? "AM" : "PM");
}

/* a day card's name without a forecast: "Today", "Mon" ... ("--" before the clock is set) */
void ui_day_label(time_t now, int k, char *buf, size_t n)
{
    static const char *const wd[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    if (!platform_time_synced()) { snprintf(buf, n, "--"); return; }
    if (k == 0) { snprintf(buf, n, "Today"); return; }
    struct tm tm;
    ui_local(ui_day_start(now, k) + 43200, &tm);
    snprintf(buf, n, "%s", wd[tm.tm_wday]);
}

void ui_fmt_date(time_t t, char *buf, size_t n)
{
    static const char *const wd[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *const mo[] = {"January", "February", "March", "April", "May", "June", "July",
                                     "August", "September", "October", "November", "December"};
    if (!platform_time_synced()) { snprintf(buf, n, "--"); return; }   /* no date before the clock */
    struct tm tm;
    ui_local(t, &tm);
    snprintf(buf, n, "%s, %d %s", wd[tm.tm_wday], tm.tm_mday, mo[tm.tm_mon]);
}

/* ---------------------------------------------------------------- sky */
static void set_theme(sky_theme_t t)
{
    if (U.sky_buf && t == U.st.theme) return;
    if (!U.sky_buf) {
        U.sky_buf = lv_draw_buf_create(UI_W, UI_H, LV_COLOR_FORMAT_RGB565, 0);
        LV_ASSERT_MALLOC(U.sky_buf);
    }
    uint32_t t0 = lv_tick_get();
    sky_render(t, U.sky_buf);
    LV_LOG_USER("sky %s rendered in %u ms", sky_name(t), (unsigned)lv_tick_elaps(t0));
    U.st.theme = t;
    lv_image_set_src(U.sky, U.sky_buf);
    lv_obj_invalidate(U.sky);
    ui_glass_refresh();                 /* the glass takes its colours from the new sky */
}

/* ---------------------------------------------------------------- data */
/* last night's CO2 out of the 24 h series (15-min windows). Runs on the LVGL thread (ui_series)
 * a moment after refresh() asked, so it redraws the Bedroom page itself. */
static void night_cb(series_t *sr, esp_err_t err, void *user)
{
    ui_state_t *s = user;
    s->night_n = 0;
    s->peak = NAN;
    if (err != ESP_OK || !sr) { series_free(sr); ui_bedroom_update(s); return; }
    struct tm tm;
    ui_local(s->now, &tm);
    time_t mid = s->now - (tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec);
    /* the night that ended at 07:30 today, or (before then) the night so far */
    time_t end = mid + 7 * 3600 + 30 * 60;
    if (s->now < end) end = s->now;
    s->night_t0 = mid - 2 * 3600;
    s->night_t1 = end;
    for (uint16_t i = 0; i < sr->n && s->night_n < (int)(sizeof(s->night_co2) / sizeof(float)); i++) {
        time_t t = sr->t0 + (time_t)i * sr->step_s;
        if (t < s->night_t0 || t > s->night_t1 || !isfinite(sr->y[i])) continue;
        s->night_co2[s->night_n++] = sr->y[i];
        if (!(sr->y[i] <= s->peak)) { s->peak = sr->y[i]; s->peak_t = t; }
    }
    series_free(sr);
    ui_bedroom_update(s);
}

bool ui_sun_day(const wx_snapshot_t *w, time_t now, int k, time_t *rise, time_t *set)
{
    const time_t d0 = ui_day_start(now, k), d1 = ui_day_start(now, k + 1);
    for (int i = 0; i < w->n_sun && i < WX_SUN_DAYS; i++)
        if (w->sun[i].rise >= d0 && w->sun[i].rise < d1) { *rise = w->sun[i].rise; *set = w->sun[i].set; return true; }
    if (k == 0 && w->sunrise) { *rise = w->sunrise; *set = w->sunset; return true; }   /* a provider without sun[] */
    *rise = *set = 0;
    return false;
}

void ui_sun_next(const wx_snapshot_t *w, time_t now, time_t *rise, time_t *set)
{
    *rise = *set = 0;
    for (int i = 0; i < w->n_sun && i < WX_SUN_DAYS; i++) {
        if (!*rise && w->sun[i].rise > now) *rise = w->sun[i].rise;
        if (!*set && w->sun[i].set > now) *set = w->sun[i].set;
    }
    if (!w->n_sun) { *rise = w->sunrise; *set = w->sunset; }
}

time_t ui_day_start(time_t now, int k)
{
    struct tm tm;
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
    tm.tm_mday += k;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

int ui_slots(const ui_state_t *s, slots_kind_t kind, bool icons, int day, chart24_slot_t *out, int max)
{
    if (!s->wx.ok) return 0;                                    /* no forecast yet */
    const wx_snapshot_t *w = &s->wx;
    const live_snapshot_t *lv = &s->live;
    /* day 0: now + the next 24 hours; day k: that calendar day, 00:00 to 21:00. Every hourly slot
     * is a point; the whole hours divisible by 3 (and now) are the labelled majors. */
    const time_t d0 = day > 0 ? ui_day_start(s->now, day) : 0, d1 = day > 0 ? ui_day_start(s->now, day + 1) : 0;
    const int max_major = day > 0 ? CHART24_COLS - 1 : CHART24_COLS;
    time_t at[CHART24_MAX];
    int n = 0, majors = 0;
    if (max > CHART24_MAX) max = CHART24_MAX;
    for (int i = day > 0 ? 0 : -1; i < w->n && n < max; i++) {
        const wx_slot_t *sl = i < 0 ? &w->now : &w->slot[i];
        if (day > 0 && (sl->dt < d0 || sl->dt >= d1)) continue;
        if (day == 0 && i >= 0 && sl->dt <= s->now) continue;
        struct tm tm;
        ui_local(i < 0 ? s->now : sl->dt, &tm);
        const bool major = i < 0 || (tm.tm_min == 0 && tm.tm_hour % 3 == 0);
        if (major && majors == max_major) break;
        chart24_slot_t *c = &out[n];
        memset(c, 0, sizeof(*c));        /* every byte: ui_chart24_set compares slots to skip a redraw */
        at[n++] = i < 0 ? s->now : sl->dt;
        c->major = major;
        c->x = major ? (float)majors++ : -1;
        c->dir = -1;
        c->t[0] = 0;
        float v;
        if (i < 0) snprintf(c->t, sizeof(c->t), "Now");
        else if (major) ui_fmt_hour(tm.tm_hour, c->t, sizeof(c->t));         /* whole hours: "3 PM" fits */
        c->pop = i < 0 ? (w->n ? w->slot[0].pop : 0) : sl->pop;
        c->icon = icons && major ? (int8_t)ui_wx_icon(sl->cond_id, i < 0 ? ui_wx_is_day(w, s->now) : sl->day) : -1;
        switch (kind) {
        case SLOTS_RAIN:
            v = c->pop;
            snprintf(c->label, sizeof(c->label), "%d%%", (int)v);
            break;
        case SLOTS_WIND:
            v = roundf(i < 0 && lv->ok[M_OUT_WIND] ? lv->v[M_OUT_WIND] : sl->wind_kmh);
            snprintf(c->label, sizeof(c->label), "%.*f", u_wind_dec(), (double)u_wind(v));
            if (major) c->dir = (int16_t)(i < 0 && lv->ok[M_OUT_WDIR] ? lroundf(lv->v[M_OUT_WDIR]) % 360 : sl->wind_deg % 360);
            break;
        case SLOTS_HUM:
            v = roundf(i < 0 && lv->ok[M_OUT_HUM] ? lv->v[M_OUT_HUM] : sl->hum);
            snprintf(c->label, sizeof(c->label), "%d%%", (int)v);
            break;
        default:
            v = i < 0 && lv->ok[M_OUT_TEMP] ? lv->v[M_OUT_TEMP] : sl->temp;
            snprintf(c->label, sizeof(c->label), "%d\xC2\xB0", (int)lroundf(u_temp(v)));
            v = roundf(v);
            break;
        }
        c->v = v;
    }
    while (n && !out[n - 1].major) n--;                          /* the curve ends on a label */
    /* minors: placed by time between the majors around them */
    for (int i = 0, pm = -1; i < n; i++) {
        if (out[i].major) { pm = i; continue; }
        int nm = i + 1;
        while (nm < n && !out[nm].major) nm++;
        if (pm < 0) { out[i].x = 0; continue; }                 /* (a day starts on a major) */
        out[i].x = out[pm].x + (float)(at[i] - at[pm]) / (float)(at[nm] - at[pm]);
    }
    return n;
}

/* ---------------------------------------------------------------- data quality */
void ui_offline_text(const ui_state_t *s, metric_id_t m, char *buf, size_t n)
{
    if (s->q[m] == Q_NONE) { snprintf(buf, n, "No data"); return; }
    time_t t = s->live.t[m];
    char b[24];
    if (t >= ui_day_start(s->now, 0)) ui_fmt_hm(t, b, sizeof(b));
    else {
        struct tm tm;
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        static const char *const MO[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        snprintf(b, sizeof(b), "%d %s", tm.tm_mday, MO[tm.tm_mon]);
    }
    snprintf(buf, n, "Offline since %s", b);
}

void ui_out_air(const ui_state_t *s, ui_air_t *a)
{
    memset(a, 0, sizeof(*a));
    a->pm25 = NAN;
    const uint8_t q = s->q[M_OUT_AQI];
    const bool owm = s->wx.air.ok && s->wx.air.aqi >= 1 && s->wx.air.aqi <= 5;
    if (q == Q_LIVE || (q == Q_STALE && !(owm && s->wx_live))) {
        /* our own sensor (EPA AQI from PM2.5, computed in the database) */
        static const char *const V[] = {"Good. Enjoy the outdoors", "Moderate. Fine for most people",
                                        "Sensitive people take care", "Unhealthy. Limit time outside",
                                        "Very unhealthy. Stay indoors", "Hazardous. Stay indoors"};
        float aqi = s->live.v[M_OUT_AQI];
        const metric_level_t *l = metric_level(M_OUT_AQI, aqi);
        const metric_def_t *d = metric_def(M_OUT_AQI);
        int k = l ? (int)(l - d->levels) : 0;
        a->src = AIR_STATION;
        a->stale = q != Q_LIVE;
        a->name = l ? l->name : "--";
        a->verdict = V[k];
        a->rgb = l ? l->rgb : UI_RGB_OFF;
        a->frac = aqi / 300;
        a->tier = k > 4 ? 4 : k;
        if (s->live.ok[M_OUT_PM25] || s->q[M_OUT_PM25] == Q_STALE) a->pm25 = s->live.v[M_OUT_PM25];
    } else if (owm) {
        /* OWM /air_pollution: a model estimate for the area, index 1..5 */
        static const char *const V[] = {"", "Good. Enjoy the outdoors", "Fair. Fine for most people",
                                        "Moderate. Sensitive people take care", "Poor. Limit time outside", "Very poor. Stay indoors"};
        a->src = AIR_OWM;
        a->stale = !s->wx_live;
        a->name = ui_wx_air_name(s->wx.air.aqi);
        a->verdict = V[s->wx.air.aqi];
        a->rgb = ui_wx_air_rgb(s->wx.air.aqi);
        a->frac = (s->wx.air.aqi - 0.5f) / 5;
        a->tier = s->wx.air.aqi - 1;
        a->pm25 = s->wx.air.pm25;
    } else {
        a->src = AIR_NONE;
        a->stale = true;
        a->tier = -1;
        a->name = "--";
        a->verdict = "No data";
    }
    if (a->stale) a->rgb = UI_RGB_OFF;
}

const metric_id_t UI_ROOM_AIR[3] = {M_IN_CO2, M_IN_PM25, M_IN_PM10};

/* the rail: the room level only moves after the AQI has held it (air_alert.h) */
static void room_air(ui_state_t *s)
{
    s->room_lvl = (int8_t)alert_feed(&s->aqi_rail, M_IN_AQI, s->live.v[M_IN_AQI], ui_live(s, M_IN_AQI), s->now);
    /* the driver: the worst current sub-reading (CO2 wins a tie: it is what ventilation fixes) */
    int best = -1;
    s->room_m = 0;
    for (int i = 0; i < 3; i++) {
        metric_id_t m = UI_ROOM_AIR[i];
        if (!ui_live(s, m)) continue;
        const metric_level_t *l = metric_level(m, s->live.v[m]);
        int k = l ? (int)(l - metric_def(m)->levels) : 0;
        if (k > best) { best = k; s->room_m = (int8_t)i; }
    }
}

static void classify(ui_state_t *s)
{
    s->src_down = 0;
    for (int i = 0; i < M_COUNT; i++) {
        metric_id_t m = (metric_id_t)i;
        uint8_t q = !s->live.ok[m] || !s->live.t[m] ? Q_NONE : live_fresh(&s->live, m, s->now) ? Q_LIVE : Q_STALE;
        s->q[m] = q;
        s->live.ok[m] = q == Q_LIVE;          /* everything downstream only trusts current data */
        if (q == Q_STALE) s->src_down |= (uint8_t)(1u << metric_def(m)->src);
    }
    db_status_t db;
    climate_get_db_status(&db);
    s->db_down = !db.connected;
    s->wx_live = s->wx.ok && s->now - s->wx.updated <= WX_STALE_S;
}

/* ---------------------------------------------------------------- notifications */
/* the newest sample of any metric of a source, 0 = never */
static time_t src_last(const ui_state_t *s, metric_src_t src)
{
    time_t t = 0;
    for (int m = 0; m < M_COUNT; m++)
        if (metric_def((metric_id_t)m)->src == src && s->live.t[m] > t) t = s->live.t[m];
    return t;
}

/* "10:51 (17 min ago)" / "10:51 (2 h ago)" / "4 Dec" */
static void fmt_since(const ui_state_t *s, time_t t, char *buf, size_t n)
{
    char hm[16];
    if (!t) { snprintf(buf, n, "start-up"); return; }
    ui_fmt_hm(t, hm, sizeof(hm));
    long min = (long)(s->now - t) / 60;
    if (t < ui_day_start(s->now, 0)) snprintf(buf, n, "%s yesterday or earlier", hm);
    else if (min < 120) snprintf(buf, n, "%s (%ld min ago)", hm, min);
    else snprintf(buf, n, "%s (%ld h ago)", hm, min / 60);
}

static void with_thousands(float v, char *buf, size_t n)
{
    int iv = (int)lroundf(v);
    if (iv >= 1000) snprintf(buf, n, "%d,%03d", iv / 1000, iv % 1000);
    else snprintf(buf, n, "%d", iv);
}

/* every refresh: each source either has a notification or not. Fed least important first,
 * so when several fire together the most important one is the chip left open */
static void update_notes(const ui_state_t *s)
{
    char t[64], d[256], since[48];

    /* the forecast: no place chosen yet (> Settings > Location), or the provider not answering */
    wx_status_t ws;
    weather_get_status(&ws);
    if (!ws.place_set) {
        snprintf(d, sizeof(d), "No place is chosen, so there is no forecast. Choose your town in Settings > Location.");
        ui_notify_set(NOTE_OWM, true, &img_li_pin_24, UI_WARN, "No place set", d, PAGE_SETTINGS);   /* > Location */
    } else {
        fmt_since(s, s->wx.updated, since, sizeof(since));
        snprintf(d, sizeof(d), "No update from %s since %s. The forecast and the current sky may be out of date; "
                               "the station's own readings are not affected. Check the internet connection.", ws.provider, since);
        ui_notify_set(NOTE_OWM, !s->wx_live, &img_li_globe_20, UI_WARN, "Forecast offline", d, PAGE_FORECAST);
    }

    /* sensors (not when the database is down: that is the one cause) */
    const bool db = s->db_down;
    fmt_since(s, src_last(s, SRC_OUT_AIR), since, sizeof(since));
    snprintf(d, sizeof(d), "No data from the outdoor air sensor since %s. Outdoor air uses the forecast's estimate for the area meanwhile.", since);
    ui_notify_set(NOTE_OUTAIR, !db && (s->src_down & (1u << SRC_OUT_AIR)), &img_li_station_20, UI_WARN,
                  "Outdoor air sensor offline", d, PAGE_OUTSIDE);

    fmt_since(s, src_last(s, SRC_BEDROOM), since, sizeof(since));
    snprintf(d, sizeof(d), "No data from the bedroom sensor since %s. Bedroom readings are the last ones received, "
                           "and air alerts are paused until it reports again.", since);
    ui_notify_set(NOTE_BEDROOM, !db && (s->src_down & (1u << SRC_BEDROOM)), &img_li_bed_20, UI_WARN,
                  "Bedroom sensor offline", d, PAGE_BEDROOM);

    /* the station: all of it, or some of its sensors */
    {
        int n_off = 0, n_all = 0;
        char which[96] = "";
        for (int m = 0; m < M_COUNT; m++) {
            const metric_def_t *md = metric_def((metric_id_t)m);
            if (md->src != SRC_STATION || s->q[m] == Q_NONE) continue;
            if (m == M_OUT_HEAT || m == M_OUT_DEW || m == M_OUT_GUST || m == M_OUT_WDIR) continue;   /* derived / paired */
            n_all++;
            if (s->q[m] != Q_STALE) continue;
            size_t l = strlen(which);
            snprintf(which + l, sizeof(which) - l, "%s%s", n_off++ ? ", " : "", md->name);
        }
        fmt_since(s, src_last(s, SRC_STATION), since, sizeof(since));
        if (n_off && n_off < n_all) {
            snprintf(t, sizeof(t), "Station: %d sensor%s offline", n_off, n_off == 1 ? "" : "s");
            snprintf(d, sizeof(d), "No data from %s since %s. The other readings are current.", which, since);
        } else {
            snprintf(t, sizeof(t), "Weather station offline");
            snprintf(d, sizeof(d), "No data from the weather station since %s. Current weather comes from the forecast meanwhile; "
                                   "Outside shows the last readings.", since);
        }
        ui_notify_set(NOTE_STATION, !db && n_off > 0, &img_li_station_20, UI_WARN, t, d, PAGE_OUTSIDE);
    }

    /* the database itself */
    fmt_since(s, s->live.updated, since, sizeof(since));
    snprintf(d, sizeof(d), "No answer from the database since %s. Every reading shown is the last one received; current "
                           "weather comes from the forecast. Check the network or the InfluxDB server.", since);
    ui_notify_set(NOTE_DB, db, &img_li_db_20, UI_WARN, "Database offline", d, PAGE_SETTINGS);   /* > Database */

    /* bedroom air at the alert tier (confirmed by the rail) */
    const bool alarm = s->room_lvl >= ALERT_ALARM;
    if (alarm) {
        const metric_level_t *al = &metric_def(M_IN_AQI)->levels[s->room_lvl];
        metric_id_t dm = UI_ROOM_AIR[s->room_m];
        char v[16], hm[16];
        with_thousands(s->live.v[dm], v, sizeof(v));
        ui_fmt_hm(s->aqi_rail.since, hm, sizeof(hm));
        const bool bad_out = ui_wx_outdoor_air_bad(&s->wx, &s->live, s->now);
        const char *todo = dm == M_IN_CO2 ? (bad_out ? "Air out for 10 minutes, then close: the air outside is poor."
                                                     : "Open a window and the door.")
                                          : "Close the windows and run the purifier.";
        snprintf(t, sizeof(t), "Bedroom air: %s", al->name);
        snprintf(d, sizeof(d), "Indoor AQI %d since %s, mostly from %s at %s %s. %s", (int)lroundf(s->live.v[M_IN_AQI]), hm,
                 metric_def(dm)->name, v, metric_def(dm)->unit, todo);
        ui_notify_set(NOTE_AIR, true, &img_li_bed_20, al->rgb, t, d, PAGE_BEDROOM);
    } else ui_notify_set(NOTE_AIR, false, NULL, 0, NULL, NULL, PAGE_HOME);
}

/* the sync icon at rest: the cloud with a tick while the database and the forecast answer, an
 * amber "!" while either does not (its notification chip says which) */
static void sync_rest(const ui_state_t *s)
{
    if (!U.sync) return;
    const bool ok = !s->db_down && s->wx_live;
    const lv_image_dsc_t *g = ok ? &img_li_cloudok_24 : &img_li_alert_24;
    if (lv_image_get_src(U.sync) == g) return;
    lv_image_set_src(U.sync, g);
    lv_obj_set_style_image_recolor(U.sync, lv_color_hex(UI_WARN), 0);
    lv_obj_set_style_image_recolor_opa(U.sync, ok ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_obj_set_style_image_opa(U.sync, ok ? 191 : LV_OPA_COVER, 0);
}

static void refresh(void)
{
    ui_state_t *s = &U.st;
    s->now = platform_time();
    weather_get(&s->wx);
    climate_get_live(&s->live);
    classify(s);
    ui_topbar_date(s->now);
    room_air(s);
    update_notes(s);
    sync_rest(s);
    for (int m = 0; m < M_COUNT; m++) climate_get_stats((metric_id_t)m, &s->st[m]);
    s->st_out_temp = s->st[M_OUT_TEMP];
    s->st_press = s->st[M_OUT_PRESS];
    ui_series_query(M_IN_CO2, RANGE_24H, 0, night_cb, s);        /* answers a moment later */
    if (climate_get_wind_rose(RANGE_24H, &s->rose) != ESP_OK) s->rose.ok = false;
    s->n_days = ui_wx_days(&s->wx, &s->st_out_temp, s->now, s->days, 5);
    set_theme(ui_wx_theme(&s->wx, s->now));
    ui_home_update(s);
    ui_forecast_update(s);
    ui_outside_update(s);
    ui_bedroom_update(s);
    ui_detail_update(s);                /* after the stats: pressure trend, rain today */
    ui_night_update(s);
    ui_settings_update(s);
}

static void refresh_cb(lv_timer_t *t) { (void)t; refresh(); }
void ui_reload(void) { refresh(); }

static void night_auto(time_t now);

/* the status-bar clock; AM / PM only on a 12-hour clock */
static void clock_show(time_t now)
{
    char hm[12];
    ui_fmt_clock(now, hm, sizeof(hm));
    lv_label_set_text(U.clock, hm);
    const char *ap = ui_fmt_ampm(now);
    lv_label_set_text(U.ampm, ap);
    lv_obj_set_hidden(U.ampm, !*ap);
}

static void clock_cb(lv_timer_t *t)
{
    (void)t;
    static int last_min = -1;
    time_t now = platform_time();
    night_auto(now);
    ui_night_tick(now);
    ui_wifi_status_update();
    int min = (int)((now / 60) % 1440);
    static bool was_synced;
    const bool synced = platform_time_synced();
    if (synced != was_synced) {                 /* the clock was just set: every time and date again */
        was_synced = synced;
        last_min = -1;
        ui_night_tick_force();
        refresh();
    }
    if (min == last_min) return;
    last_min = min;
    clock_show(now);
    if (min % 15 == 0) refresh();    /* theme follows sunrise/sunset between data refreshes */
}

void ui_units_changed(void)
{
    clock_show(platform_time());
    ui_night_tick_force();
    refresh();
}

/* ---------------------------------------------------------------- pages */
/* the content pages have dots; Settings has none */
static void set_dots(int page)
{
    for (int i = 0; i < PAGE_SETTINGS; i++) {
        lv_obj_set_width(U.dots[i], i == page ? 22 : 8);
        lv_obj_set_style_bg_opa(U.dots[i], i == page ? LV_OPA_COVER : 102, 0);
    }
    lv_obj_set_hidden(U.dots_row, page == PAGE_SETTINGS || ui_detail_is_open());
}

/* a cover came or went (the system screen): the buddy rests or plays on */
void ui_pause_check(void) { life_pause(U.page != 0 || ui_detail_is_open()); }

/* the detail page covers the tiles: no page dots, and the buddy rests */
void ui_detail_shown(bool shown)
{
    lv_obj_set_hidden(U.dots_row, shown || U.page == PAGE_SETTINGS);
    life_pause(shown || U.page != 0);
}

static lv_draw_buf_t *g_data_bg;
lv_draw_buf_t *ui_data_bg(void)
{
    if (!g_data_bg) {
        g_data_bg = lv_draw_buf_create(UI_W, UI_H, LV_COLOR_FORMAT_RGB565, 0);
        if (g_data_bg) sky_render(SKY_DATA, g_data_bg);
    }
    return g_data_bg;
}

static void on_page(lv_event_t *e)
{
    (void)e;
    lv_obj_t *act = lv_tileview_get_tile_active(U.tv);
    for (int i = 0; i < UI_PAGES; i++)
        if (U.tiles[i] == act) { U.page = i; set_dots(i); }
    life_pause(U.page != 0);
}

static uint32_t g_settled;              /* when the last page change happened (tap quiet time) */
static int g_swipe;                     /* this touch is a page swipe: -1 left, +1 right, 0 none */

/* ---------------------------------------------------------------- navigation
 * Page changes are instant cuts; the tileview never scrolls under a finger (see on_scroll_begin). */
void ui_goto(ui_page_t page)
{
    ui_detail_close();                  /* e.g. a notification's "Open Bedroom" while a history is open */
    if ((int)page < 0 || page >= UI_PAGES || (int)page == U.page) return;
    lv_tileview_set_tile(U.tv, U.tiles[page], LV_ANIM_OFF);
    U.page = page;
    set_dots(page);
    life_pause(page != 0);
    g_settled = lv_tick_get();
}

/* ---------------------------------------------------------------- touch guards
 * A swipe must be clearly sideways; a tap must not travel or follow a page change too closely. */
#define SWIPE_LIMIT_PX 24               /* travel before a drag can become a swipe */
#define SWIPE_SLOPE 1.7f                /* |dx| >= 1.7 |dy|: within ~30 degrees of horizontal */
#define TAP_SLOP_PX 12
#define TAP_QUIET_MS 300

static lv_point_t g_press;              /* where the current touch went down (any pointer) */

/* Home's page pill hides after HOME_IDLE_MS without a touch, back on any touch */
#define HOME_IDLE_MS 10000
static bool g_home_shown = true;
static uint32_t g_home_idle_ms = HOME_IDLE_MS;

static void home_show(bool show)
{
    if (show == g_home_shown) return;
    g_home_shown = show;
    ui_topbar_home_pill_show(show);
}

/* Back to Home after HOME_TIMEOUT_MS without a touch (ui_set_home_timeout; 0: never) */
#define HOME_TIMEOUT_MS 60000
static uint32_t g_home_timeout_ms = HOME_TIMEOUT_MS;
void ui_set_home_timeout(uint32_t ms) { g_home_timeout_ms = ms; }

/* Something covers the pages: a full-screen child of the screen other than the sky, the pages
 * and the history page (a sheet, the night clock, an update, the setup, the notification panel). */
static bool cover_open(void)
{
    lv_obj_t *scr = lv_screen_active();
    const uint32_t n = lv_obj_get_child_count(scr);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *c = lv_obj_get_child(scr, (int32_t)i);
        if (c == U.sky || c == U.tv || c == ui_detail_root() || lv_obj_is_hidden(c)) continue;
        if (lv_obj_get_width(c) >= UI_W && lv_obj_get_height(c) >= UI_H) return true;
    }
    return false;
}

static void home_idle_cb(lv_timer_t *t)
{
    (void)t;
    const uint32_t idle = lv_display_get_inactive_time(NULL);
    if (g_home_shown && idle >= g_home_idle_ms) home_show(false);
    if (g_home_timeout_ms && idle >= g_home_timeout_ms && (U.page != PAGE_HOME || ui_detail_is_open()) && !cover_open()) {
        LV_LOG_USER("back to Home after %u s without a touch", (unsigned)(idle / 1000));
        ui_goto(PAGE_HOME);             /* closes a history too */
    }
}

static void on_indev_press(lv_event_t *e)
{
    lv_indev_get_point(lv_event_get_target(e), &g_press);
    g_swipe = 0;
    home_show(true);
}

static void on_tap_guard(lv_event_t *e)
{
    lv_indev_t *in = lv_indev_active();
    lv_point_t p = g_press;
    if (in) lv_indev_get_point(in, &p);
    bool moved = LV_ABS(p.x - g_press.x) > TAP_SLOP_PX || LV_ABS(p.y - g_press.y) > TAP_SLOP_PX;
    if (moved || lv_tick_elaps(g_settled) < TAP_QUIET_MS)
        lv_event_stop_processing(e);                          /* the tap's own callback never runs */
}

/* ---------------------------------------------------------------- refresh (pull down on Home)
 * Sync icon: spinner (at least REF_SPIN_MS), then a tick or "!", then the sync icon again. */
#define REF_SPIN_MS 700
#define REF_OK_MS 2500
#define REF_FAIL_MS 4000
typedef enum { RF_IDLE, RF_SPIN, RF_OK, RF_FAIL } rf_state_t;
static struct {
    rf_state_t st;
    volatile bool done;                 /* set by the data layer's callback (any task) */
    volatile esp_err_t err;
    uint32_t t0;
    lv_timer_t *tm;
} RF;

static void sync_show(rf_state_t st)
{
    lv_obj_set_hidden(U.sync, st != RF_IDLE);
    lv_obj_set_hidden(U.spin, st != RF_SPIN);
    lv_obj_set_hidden(U.result, st != RF_OK && st != RF_FAIL);
    if (st == RF_OK || st == RF_FAIL) {
        lv_image_set_src(U.result, st == RF_OK ? &img_li_check_24 : &img_li_alert_24);
        lv_obj_set_style_image_recolor(U.result, lv_color_hex(st == RF_OK ? UI_GOOD : UI_WARN), 0);
    }
}

static void refresh_done(esp_err_t err, void *user) { (void)user; RF.err = err; RF.done = true; }

static void refresh_tick(lv_timer_t *t)
{
    (void)t;
    const uint32_t el = lv_tick_elaps(RF.t0);
    if (RF.st == RF_SPIN && RF.done && el >= REF_SPIN_MS) {
        RF.st = RF.err == ESP_OK ? RF_OK : RF_FAIL;
        RF.t0 = lv_tick_get();
        refresh();                                              /* the fresh data, or the statuses of a failure */
        LV_LOG_USER("refresh %s", RF.st == RF_OK ? "ok" : "failed");
        sync_show(RF.st);
    } else if ((RF.st == RF_OK && el >= REF_OK_MS) || (RF.st == RF_FAIL && el >= REF_FAIL_MS)) {
        RF.st = RF_IDLE;
        sync_show(RF_IDLE);
        lv_timer_pause(RF.tm);
    }
}

/* background fetches (data_busy()) show the spinner too, no tick; a pull owns the icon while it runs */
static struct { bool spin; uint32_t t0; } BG;

static void busy_tick(lv_timer_t *t)
{
    (void)t;
    const bool busy = data_busy();
    if (RF.st != RF_IDLE) { BG.spin = false; return; }       /* a pull shows its own result */
    if (busy && !BG.spin) {
        BG.spin = true;
        BG.t0 = lv_tick_get();
        sync_show(RF_SPIN);
    } else if (!busy && BG.spin && lv_tick_elaps(BG.t0) >= REF_SPIN_MS) {
        BG.spin = false;
        sync_show(RF_IDLE);
        refresh();                                              /* what was fetched, on screen now */
    }
}

static void refresh_now(void);
void ui_refresh_now(void) { refresh_now(); }
ui_refresh_t ui_refresh_state(void) { return (ui_refresh_t)RF.st; }

static void refresh_now(void)
{
    if (RF.st == RF_SPIN) return;                              /* one at a time */
    RF.st = RF_SPIN;
    RF.done = false;
    RF.t0 = lv_tick_get();
    sync_show(RF_SPIN);
    lv_timer_resume(RF.tm);
    if (climate_refresh(refresh_done, NULL) != ESP_OK) { RF.err = ESP_FAIL; RF.done = true; }
}

/* ---------------------------------------------------------------- night clock
 * Manual: swipe up from the bottom edge. Auto: inside the night window after NIGHT_IDLE_MS idle. */
#define NIGHT_IDLE_MS 60000
static struct { bool in_window, was_auto; } NT;

static bool night_window(const display_cfg_t *c, time_t now)
{
    struct tm tm;
    ui_local(now, &tm);
    const int h = tm.tm_hour, a = c->night_start_h, b = c->night_end_h;
    return a == b ? false : a < b ? (h >= a && h < b) : (h >= a || h < b);   /* may wrap midnight */
}

static void night_open(bool automatic)
{
    if (ui_night_shown()) return;
    display_cfg_t c;
    display_cfg_load(&c);
    NT.was_auto = automatic;
    ui_night_show(c.night_tone ? NIGHT_RED : NIGHT_AMBER);
    ui_life_pause(true);
    display_set_backlight(c.dim_brightness);
}

static void night_close(void)
{
    if (!ui_night_shown()) return;
    display_cfg_t c;
    display_cfg_load(&c);
    ui_night_hide();
    life_pause(U.page != 0 || ui_detail_is_open());
    display_set_backlight(c.auto_dim && night_window(&c, platform_time()) ? c.dim_brightness : c.brightness);
}

static void night_wake(void) { night_close(); }             /* a tap on the night clock */
void ui_night_now(void) { night_open(false); }

/* auto: inside the window, only once the screen has been idle for NIGHT_IDLE_MS */
static void night_auto(time_t now)
{
    if (ui_setup_active() || ui_update_shown() || !platform_time_synced()) return;   /* not before the clock is set */
    display_cfg_t c;
    display_cfg_load(&c);
    const bool in = night_window(&c, now);
    if (!in && NT.in_window && ui_night_shown() && NT.was_auto) {
        ui_goto(PAGE_HOME);                                    /* morning: the day starts on Home */
        night_close();
    } else if (in && c.night_clock && !ui_night_shown() && lv_display_get_inactive_time(NULL) >= NIGHT_IDLE_MS)
        night_open(true);
    NT.in_window = in;
}

/* ---------------------------------------------------------------- edge gestures
 * Judged on release from the press point, steep only (the same slope as the swipe guard):
 *   up from the bottom edge (anywhere)  -> night clock
 *   down from the top bar (Home only)   -> refresh */
#define EDGE_BOTTOM_PX 70               /* the swipe must start this close to the bottom */
#define NIGHT_SWIPE_PX 140
#define PULL_ZONE_PX 120                /* the pull must start in the top bar band */
#define PULL_PX 110
#define PAGE_SWIPE_PX 72                /* a page swipe: this much sideways travel by the time it lifts */

/* the neighbour in the swipe's direction: a finger moving left (dir -1) brings the page on the right */
static void swipe_page(int dir)
{
    const int col = ui_page_col((ui_page_t)U.page) - dir;
    for (int i = 0; i < UI_PAGES; i++)
        if (ui_page_col((ui_page_t)i) == col) { ui_goto((ui_page_t)i); return; }
}

/* a page swipe was dropped from LVGL (on_scroll_begin), so LVGL sends no release for it: follow
 * the finger here until it lifts, then judge the whole travel */
static lv_timer_t *g_swipe_tm;
static lv_indev_t *g_swipe_in;

static void swipe_tick(lv_timer_t *t)
{
    if (!g_swipe || !g_swipe_in) { lv_timer_pause(t); return; }
    if (lv_indev_get_state(g_swipe_in) == LV_INDEV_STATE_PRESSED) return;
    lv_timer_pause(t);
    const int swipe = g_swipe;
    g_swipe = 0;
    lv_point_t p;
    lv_indev_get_point(g_swipe_in, &p);                               /* the last point, where it lifted */
    const int32_t dx = p.x - g_press.x, dy = p.y - g_press.y;
    if (ui_night_shown() || ui_setup_active() || ui_update_shown() || ui_detail_is_open()) return;
    if (dx * swipe >= PAGE_SWIPE_PX && LV_ABS(dx) >= SWIPE_SLOPE * LV_ABS(dy)) swipe_page(swipe);
}

static void on_indev_release(lv_event_t *e)
{
    lv_indev_t *in = lv_event_get_target(e);
    if (ui_night_shown() || ui_setup_active() || ui_update_shown()) return;   /* no gestures in setup */
    lv_point_t p;
    lv_indev_get_point(in, &p);
    const int32_t dx = p.x - g_press.x, dy = p.y - g_press.y;
    if (LV_ABS(dy) < SWIPE_SLOPE * LV_ABS(dx)) return;          /* not steep enough */
    if (g_press.y >= UI_H - EDGE_BOTTOM_PX && dy <= -NIGHT_SWIPE_PX) night_open(false);
    else if (g_press.y < PULL_ZONE_PX && dy >= PULL_PX && U.page == PAGE_HOME && !ui_detail_is_open()) refresh_now();
}

/* tap targets: cards are plain boxes (not clickable), so their children never take the press.
 * LVGL sends no click when the press turned into a swipe; the guard drops the rest. */
void ui_tap(lv_obj_t *obj, lv_event_cb_t cb, void *user)
{
    lv_obj_set_clickable(obj, true);
    lv_opa_t opa = lv_obj_get_style_bg_opa(obj, LV_PART_MAIN);
    ui_glass_pressed(obj, (lv_opa_t)LV_MIN(255, opa + 30));     /* tinted glass: its own pressed colour */
    lv_obj_add_event_cb(obj, on_tap_guard, LV_EVENT_SHORT_CLICKED, NULL);   /* before cb: it can stop it */
    lv_obj_add_event_cb(obj, cb, LV_EVENT_SHORT_CLICKED, user);
}

/* a drag that would scroll the tileview: dropped before LVGL applies it, judged as a swipe on release */
static void on_scroll_begin(lv_event_t *e)
{
    (void)e;
    lv_indev_t *in = lv_indev_active();
    if (!in || lv_indev_get_state(in) != LV_INDEV_STATE_PRESSED) return;   /* ui_goto's own switch */
    /* LVGL zeroes scroll_sum before this event (and only demands |dx| > |dy|): measure the
     * travel from the press point instead */
    lv_point_t p;
    lv_indev_get_point(in, &p);
    const int32_t dx = p.x - g_press.x, dy = p.y - g_press.y;
    g_swipe = LV_ABS(dx) >= SWIPE_SLOPE * LV_ABS(dy) ? (dx < 0 ? -1 : 1) : 0;   /* too steep: nothing */
    lv_indev_reset(in, NULL);
    lv_indev_wait_release(in);                                     /* this touch does nothing more */
    g_settled = lv_tick_get();
    if (!g_swipe) return;
    g_swipe_in = in;
    if (!g_swipe_tm) g_swipe_tm = lv_timer_create(swipe_tick, 20, NULL);
    lv_timer_resume(g_swipe_tm);
}

/* ---------------------------------------------------------------- wi-fi glyphs */
int ui_wifi_level(int rssi) { return rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : 1; }

const char *ui_wifi_word(int rssi)
{
    static const char *const W[5] = {"", "weak", "fair", "good", "excellent"};
    return W[ui_wifi_level(rssi)];
}

const lv_image_dsc_t *ui_wifi_glyph(bool connected, int rssi, bool small)
{
    static const lv_image_dsc_t *const G[2][5] = {
        {&img_li_wifioff_24, &img_li_wifi1_24, &img_li_wifi2_24, &img_li_wifi3_24, &img_li_wifi_24},
        {&img_li_wifioff_22, &img_li_wifi1_22, &img_li_wifi2_22, &img_li_wifi3_22, &img_li_wifi_22},
    };
    return G[small][connected ? ui_wifi_level(rssi) : 0];
}

void ui_wifi_status_update(void)
{
    if (!U.wifi) return;
    wifi_status_t w;
    wifi_get_status(&w);
    const lv_image_dsc_t *g = ui_wifi_glyph(w.connected, w.rssi, false);
    if (lv_image_get_src(U.wifi) != g) lv_image_set_src(U.wifi, g);
    ui_wifi_page_tick();
}

static void on_gear(lv_event_t *e) { (void)e; ui_goto(PAGE_SETTINGS); }

static void build_status(lv_obj_t *scr)
{
    /* right: chips, wifi, sync, clock, gear */
    lv_obj_t *r = ui_row(scr, 22, LV_FLEX_ALIGN_CENTER);
    U.status = r;
    lv_obj_set_height(r, 52);
    lv_obj_align(r, LV_ALIGN_TOP_RIGHT, -36, 24);

    ui_notify_init(r);                  /* notification chips, left of the wifi icon */
    U.wifi = ui_icon(r, &img_li_wifi_24, UI_WHITE, 0);
    lv_obj_set_style_image_opa(U.wifi, 191, 0);
    U.sync = ui_icon(r, &img_li_cloudok_24, UI_WHITE, 0);
    lv_obj_set_style_image_opa(U.sync, 191, 0);
    U.spin = lv_spinner_create(r);                               /* refreshing (pull down on Home) */
    lv_obj_set_size(U.spin, 24, 24);
    lv_obj_set_clickable(U.spin, false);
    lv_spinner_set_anim_params(U.spin, 900, 240);
    lv_obj_set_style_arc_width(U.spin, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(U.spin, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(U.spin, 56, LV_PART_MAIN);
    lv_obj_set_style_arc_width(U.spin, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(U.spin, lv_color_white(), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(U.spin, true, LV_PART_INDICATOR);
    U.result = ui_icon(r, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
    lv_obj_set_hidden(U.spin, true);
    lv_obj_set_hidden(U.result, true);
    lv_obj_t *ck = ui_row(r, 6, LV_FLEX_ALIGN_END);             /* digits + AM / PM on one baseline */
    U.clock = ui_label(ck, "--:--", UI_W500, 44, UI_WHITE, LV_OPA_COVER);
    U.ampm = ui_label(ck, "", UI_W600, 20, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_margin_bottom(U.ampm, AMPM_LIFT, 0);
    lv_obj_t *gear = ui_icon(r, &img_li_gear_28, UI_WHITE, 0);
    lv_obj_set_ext_click_area(gear, 14);
    ui_tap(gear, on_gear, NULL);

    /* page dots: 8 px, active 22 px wide, 10 px gap, just above the gesture bar */
    lv_obj_t *d = ui_row(scr, 10, LV_FLEX_ALIGN_CENTER);
    U.dots_row = d;
    lv_obj_align(d, LV_ALIGN_BOTTOM_MID, 0, -16);

    /* gesture bar: swipe up for the night clock; global, so it stays put under a page swipe */
    lv_obj_t *bar = ui_card(scr, 0, 0, 134, 5, 140, 3);
    lv_obj_set_style_bg_color(bar, lv_color_white(), 0);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -5);
    for (int i = 0; i < UI_PAGES; i++) {
        if (i < PAGE_SETTINGS) U.dots[i] = ui_card(d, 0, 0, 8, 8, 102, 4);
    }
    set_dots(0);
}

/* ---------------------------------------------------------------- snapshot (simulator) */
#if HELIA_SIM && LV_USE_SNAPSHOT && LV_USE_LODEPNG
#include "src/libs/lodepng/lodepng.h"   /* LVGL's copy */

static void snapshot_cb(lv_timer_t *t)
{
    const char *path = lv_timer_get_user_data(t);
    lv_obj_t *scr = lv_screen_active();
    lv_refr_now(NULL);
    lv_draw_buf_t *b = lv_snapshot_take(scr, LV_COLOR_FORMAT_RGB565);
    if (!b) { fprintf(stderr, "snapshot failed\n"); exit(2); }
    const uint32_t w = b->header.w, h = b->header.h;
    uint8_t *rgba = malloc((size_t)w * h * 4);
    for (uint32_t y = 0; y < h; y++) {
        const uint16_t *row = (const uint16_t *)(b->data + (size_t)y * b->header.stride);
        for (uint32_t x = 0; x < w; x++) {
            uint16_t p = row[x];
            uint8_t *o = rgba + ((size_t)y * w + x) * 4;
            o[0] = (uint8_t)(((p >> 11) & 31) * 255 / 31);
            o[1] = (uint8_t)(((p >> 5) & 63) * 255 / 63);
            o[2] = (uint8_t)((p & 31) * 255 / 31);
            o[3] = 255;
        }
    }
    unsigned char *png = NULL;
    size_t png_size = 0;
    unsigned err = lodepng_encode32(&png, &png_size, rgba, w, h);   /* to memory: lodepng's file I/O goes through lv_fs */
    free(rgba);
    if (!err) {
        FILE *f = fopen(path, "wb");
        if (!f || fwrite(png, 1, png_size, f) != png_size) err = 79;
        if (f) fclose(f);
    }
    lv_free(png);
    lv_draw_buf_destroy(b);
    if (err) { fprintf(stderr, "png: %s\n", lodepng_error_text(err)); exit(2); }
    printf("snapshot: %s\n", path);
    exit(0);
}
#endif

/* ---------------------------------------------------------------- UI_PERF=1: render time per frame */
static struct { int64_t start, sum, max; uint32_t frames, px; int64_t window; } P;

static void perf_cb(lv_event_t *e)
{
    lv_event_code_t c = lv_event_get_code(e);
    int64_t now = esp_timer_get_time();
    if (c == LV_EVENT_RENDER_START) { P.start = now; return; }
    int64_t d = now - P.start;
    P.sum += d;
    if (d > P.max) P.max = d;
    P.frames++;
    if (!P.window) P.window = now;
    if (now - P.window >= 5000000) {
        printf("perf: %u frames in 5 s, render avg %.2f ms, max %.2f ms\n", (unsigned)P.frames,
               P.frames ? P.sum / 1000.0 / P.frames : 0.0, P.max / 1000.0);
        fflush(stdout);
        P.sum = P.max = 0;
        P.frames = 0;
        P.window = now;
    }
}

/* ---------------------------------------------------------------- UI_BENCH=1: relative cost (simulator)
 * Per page: jump and full-render time, then Home idling. Compare builds on one machine; prints and exits. */
#define BENCH_RENDERS 60
static struct { int phase; int64_t t0, busy; uint32_t frames; } BN;

/* draw accounting: pixels and tasks per draw kind, tasks counted once per 50-row strip */
typedef enum { DK_FILL, DK_FILL_T, DK_GRAD, DK_GRAD_T, DK_BORDER, DK_SHADOW, DK_LABEL, DK_IMG565, DK_IMG, DK_IMG_RC,
               DK_IMG_TF, DK_LAYER, DK_LINE, DK_ARC, DK_TRI, DK_MASK, DK_OTHER, DK_COUNT } dkind_t;
static const char *const DK_NAME[DK_COUNT] = {"fill", "fill_t", "grad", "grad_t", "border", "shadow", "label", "img565",
                                               "img", "img_rc", "img_tf", "layer", "line", "arc", "tri", "mask", "other"};
/* rough device ns per pixel and ~12 µs per task: an estimate for comparing builds */
static const float DK_NS[DK_COUNT] = {8, 100, 14, 110, 60, 120, 0, 27, 75, 90, 160, 90, 60, 60, 40, 40, 50};
#define DK_TASK_US 12.0f
#define DK_LABEL_US 25.0f        /* per label task per strip, glyphs included */
static struct { uint64_t px[DK_COUNT]; uint32_t n[DK_COUNT]; } DC;
static int32_t (*dc_orig)(lv_draw_unit_t *, lv_layer_t *);

static dkind_t dc_kind(const lv_draw_task_t *t)
{
    const void *d = lv_draw_task_get_draw_dsc((lv_draw_task_t *)t);
    switch (lv_draw_task_get_type((lv_draw_task_t *)t)) {
    case LV_DRAW_TASK_TYPE_FILL: {
        const lv_draw_fill_dsc_t *f = d;
        bool grad = f->grad.dir != LV_GRAD_DIR_NONE;
        bool tr = f->opa < LV_OPA_MAX || f->base.layer->opa < LV_OPA_MAX ||
                  (grad && (f->grad.stops[0].opa < LV_OPA_MAX || f->grad.stops[1].opa < LV_OPA_MAX));
        return grad ? (tr ? DK_GRAD_T : DK_GRAD) : (tr ? DK_FILL_T : DK_FILL);
    }
    case LV_DRAW_TASK_TYPE_BORDER: return DK_BORDER;
    case LV_DRAW_TASK_TYPE_BOX_SHADOW: return DK_SHADOW;
    case LV_DRAW_TASK_TYPE_LETTER:
    case LV_DRAW_TASK_TYPE_LABEL: return DK_LABEL;
    case LV_DRAW_TASK_TYPE_IMAGE: {
        const lv_draw_image_dsc_t *im = d;
        if (im->rotation || im->scale_x != LV_SCALE_NONE || im->scale_y != LV_SCALE_NONE || im->skew_x || im->skew_y) return DK_IMG_TF;
        if (im->recolor_opa > LV_OPA_MIN) return DK_IMG_RC;
        return im->header.cf == LV_COLOR_FORMAT_RGB565 && im->opa >= LV_OPA_MAX ? DK_IMG565 : DK_IMG;
    }
    case LV_DRAW_TASK_TYPE_LAYER: return DK_LAYER;
    case LV_DRAW_TASK_TYPE_LINE: return DK_LINE;
    case LV_DRAW_TASK_TYPE_ARC: return DK_ARC;
    case LV_DRAW_TASK_TYPE_TRIANGLE: return DK_TRI;
    case LV_DRAW_TASK_TYPE_MASK_RECTANGLE:
    case LV_DRAW_TASK_TYPE_MASK_BITMAP: return DK_MASK;
    default: return DK_OTHER;
    }
}

static int32_t dc_dispatch(lv_draw_unit_t *u, lv_layer_t *layer)
{
    lv_draw_task_t *t = lv_draw_get_available_task(layer, NULL, 1 /* SW */);
    if (t) {
        dkind_t k = dc_kind(t);
        lv_area_t a;
        const lv_area_t *src = k == DK_IMG_TF ? &t->_real_area : &t->area;
        if (lv_area_intersect(&a, src, &t->clip_area)) {
            /* in a layer the coordinates are the layer's: count once */
            int32_t y1 = a.y1 + (layer->parent ? 0 : 0);
            const lv_draw_line_dsc_t *ld = k == DK_LINE ? lv_draw_task_get_draw_dsc(t) : NULL;
            if (ld && ld->points && ld->point_cnt > 1) {
                /* a polyline: LVGL draws each segment over its own box, not the whole list's */
                for (uint32_t i = 0; i + 1 < ld->point_cnt; i++) {
                    const lv_point_precise_t p = ld->points[i], q = ld->points[i + 1];
                    if (p.x == LV_DRAW_LINE_POINT_NONE || q.x == LV_DRAW_LINE_POINT_NONE) continue;
                    const int32_t hw = ld->width / 2 + 1;
                    lv_area_t sa = {(int32_t)LV_MIN(p.x, q.x) - hw, (int32_t)LV_MIN(p.y, q.y) - hw,
                                    (int32_t)LV_MAX(p.x, q.x) + hw, (int32_t)LV_MAX(p.y, q.y) + hw}, sc;
                    if (lv_area_intersect(&sc, &sa, &t->clip_area)) DC.px[k] += (uint64_t)lv_area_get_size(&sc);
                }
            } else
                DC.px[k] += (uint64_t)lv_area_get_size(&a);
            if (getenv("UI_BENCH_BIG") && lv_area_get_size(&a) > 200000) {
                const lv_draw_dsc_base_t *b = lv_draw_task_get_draw_dsc(t);
                lv_obj_t *o = b->obj;
                fprintf(stderr, "big %s %d px obj %s parent %s\n", DK_NAME[k], (int)lv_area_get_size(&a),
                        o && o->class_p->name ? o->class_p->name : "?", o && lv_obj_get_parent(o) && lv_obj_get_parent(o)->class_p->name ? lv_obj_get_parent(o)->class_p->name : "?");
            }
            DC.n[k] += layer->parent ? 1 : (uint32_t)(a.y2 / 50 - y1 / 50 + 1);
        }
    }
    return dc_orig(u, layer);
}

static void dc_install(void)
{
    for (lv_draw_unit_t *u = LV_GLOBAL_DEFAULT()->draw_info.unit_head; u; u = u->next)
        if (u->name && !strncmp(u->name, "SW", 2) && u->dispatch_cb != dc_dispatch) {
            dc_orig = u->dispatch_cb;
            u->dispatch_cb = dc_dispatch;
            return;
        }
}

/* "kind kpx/tasks ..." and the device estimate, per `div` frames */
static void dc_print(const char *what, uint32_t div)
{
    char line[512];
    int o = 0;
    float est = 0;
    uint32_t tasks = 0;
    if (!div) div = 1;
    for (int k = 0; k < DK_COUNT; k++) {
        if (!DC.n[k]) continue;
        float kpx = DC.px[k] / 1000.0f / div, n = (float)DC.n[k] / div;
        est += k == DK_LABEL ? n * DK_LABEL_US / 1000 : kpx * DK_NS[k] / 1000 + n * DK_TASK_US / 1000;
        tasks += DC.n[k];
        o += snprintf(line + o, sizeof(line) - (size_t)o, " %s %.0fk/%.0f", DK_NAME[k], kpx, n);
        if (o >= (int)sizeof(line) - 40) break;
    }
    printf("draw : %-9s ~%.0f ms device est, %u tasks |%s\n", what, est, (unsigned)(tasks / div), line);
    memset(&DC, 0, sizeof(DC));
}

static void bench_frame_cb(lv_event_t *e)
{
    static int64_t s;
    int64_t now = esp_timer_get_time();
    if (lv_event_get_code(e) == LV_EVENT_RENDER_START) { s = now; return; }
    BN.busy += now - s;
    BN.frames++;
}

static void bench_cb(lv_timer_t *t)
{
    static const ui_page_t order[] = {PAGE_FORECAST, PAGE_OUTSIDE, PAGE_BEDROOM, PAGE_SETTINGS, PAGE_HOME};
    static const char *names[] = {"Home", "Forecast", "Outside", "Bedroom", "Settings"};
    lv_obj_t *scr = lv_screen_active();
    if (lv_tick_get() < 2500) return;           /* let the pages settle */
    if (!dc_orig) dc_install();
    if (ui_detail_is_open()) {                  /* UI_DETAIL set: the history screen instead */
        int64_t r[BENCH_RENDERS], a;
        for (int i = 0; i < BENCH_RENDERS; i++) {
            lv_obj_invalidate(scr);
            a = esp_timer_get_time();
            lv_refr_now(NULL);
            r[i] = esp_timer_get_time() - a;
            for (int j = i; j > 0 && r[j] < r[j - 1]; j--) { int64_t x = r[j]; r[j] = r[j - 1]; r[j - 1] = x; }
        }
        printf("bench: %-9s full render median %6.2f ms (min %.2f)\n", "Detail", r[BENCH_RENDERS / 2] / 1000.0, r[0] / 1000.0);
        memset(&DC, 0, sizeof(DC));
        lv_obj_invalidate(scr);
        lv_refr_now(NULL);
        dc_print("Detail", 1);
        int n = 0;
        int64_t busy = 0;
        for (int k = 0; k < 40; k++) {
            n = ui_detail_bench_cursor(k);
            a = esp_timer_get_time();
            lv_refr_now(NULL);
            busy += esp_timer_get_time() - a;
        }
        printf("bench: cursor moves (%d points): %.2f ms/move\n", n, busy / 1000.0 / 40);
        dc_print("cursor", 40);
        fflush(stdout);
        exit(0);
    }
    if (BN.phase < 5) {
        ui_page_t p = order[BN.phase];
        int64_t a = esp_timer_get_time();
        ui_goto(p);
        lv_refr_now(NULL);
        int64_t jump = esp_timer_get_time() - a;
        int64_t r[BENCH_RENDERS];
        for (int i = 0; i < BENCH_RENDERS; i++) {
            lv_obj_invalidate(scr);
            a = esp_timer_get_time();
            lv_refr_now(NULL);
            r[i] = esp_timer_get_time() - a;
            for (int j = i; j > 0 && r[j] < r[j - 1]; j--) { int64_t x = r[j]; r[j] = r[j - 1]; r[j - 1] = x; }
        }
        printf("bench: %-9s jump %6.2f ms   full render median %6.2f ms (min %.2f)\n", names[p], jump / 1000.0,
               r[BENCH_RENDERS / 2] / 1000.0, r[0] / 1000.0);
        memset(&DC, 0, sizeof(DC));
        lv_obj_invalidate(scr);
        lv_refr_now(NULL);
        dc_print(names[p], 1);
        BN.phase++;
        return;
    }
    if (BN.phase == 5) {                        /* Home now shown: watch it idle */
        lv_display_add_event_cb(lv_display_get_default(), bench_frame_cb, LV_EVENT_RENDER_START, NULL);
        lv_display_add_event_cb(lv_display_get_default(), bench_frame_cb, LV_EVENT_RENDER_READY, NULL);
        BN.t0 = esp_timer_get_time();
        memset(&DC, 0, sizeof(DC));
        BN.busy = 0;
        BN.frames = 0;
        BN.phase++;
        return;
    }
    int64_t el = esp_timer_get_time() - BN.t0;
    const char *bs = ui_env("UI_BENCH_S");                          /* how long to watch Home (default 5 s) */
    const int secs = bs && atoi(bs) > 0 ? atoi(bs) : 5;
    if (el < secs * 1000000LL) return;
    printf("bench: Home idle %d s: %u frames, render %.2f ms/frame, %.1f ms/s busy\n", secs, (unsigned)BN.frames,
           BN.frames ? BN.busy / 1000.0 / BN.frames : 0.0, BN.busy / 1000.0 / (el / 1e6));
    dc_print("Home idle", BN.frames);
    fflush(stdout);
    lv_timer_delete(t);
    exit(0);
}

/* ---------------------------------------------------------------- init */
#if HELIA_SIM && LV_USE_SNAPSHOT && LV_USE_LODEPNG
/* UI_TAPS="x,y;x,y": a virtual pointer taps each point, one per UI_TAP_MS;
 * "x,y,ms" holds for ms, "x,y,ms>x2,y2" drags to x2,y2 over ms */
#define TAP_PERIOD_MS 1000
#define TAP_MAX 64
static struct { int32_t x[TAP_MAX], y[TAP_MAX], x2[TAP_MAX], y2[TAP_MAX], hold[TAP_MAX]; int n; uint32_t t0, period; } T;

static void taps_read(lv_indev_t *in, lv_indev_data_t *d)
{
    (void)in;
    uint32_t el = lv_tick_elaps(T.t0);
    int k = (int)(el / T.period);
    int j = k < T.n ? k : T.n - 1;
    int32_t ph = (int32_t)(el % T.period) - (int32_t)(T.period / 5);   /* press at 1/5 of the period */
    bool down = k < T.n && ph >= 0 && ph < T.hold[j];
    float f = T.hold[j] ? LV_CLAMP(0.0f, (float)ph / (float)T.hold[j], 1.0f) : 0;
    if (k >= T.n) f = 1;
    d->point.x = T.x[j] + (int32_t)((float)(T.x2[j] - T.x[j]) * f);
    d->point.y = T.y[j] + (int32_t)((float)(T.y2[j] - T.y[j]) * f);
    d->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static int taps_start(const char *spec)
{
    if (!spec || !*spec) return 0;
    for (const char *p = spec; *p && T.n < TAP_MAX;) {
        int x, y, used = 0;
        if (sscanf(p, "%d,%d%n", &x, &y, &used) != 2) break;
        p += used;
        int hold = 100, x2 = x, y2 = y;
        if (*p == ',' && sscanf(p, ",%d%n", &hold, &used) == 1) p += used;
        if (*p == '>' && sscanf(p, ">%d,%d%n", &x2, &y2, &used) == 2) p += used;
        T.x[T.n] = x; T.y[T.n] = y; T.x2[T.n] = x2; T.y2[T.n] = y2; T.hold[T.n] = hold; T.n++;
        if (*p == ';') p++;
    }
    if (!T.n) return 0;
    const char *pm = ui_env("UI_TAP_MS");
    T.period = pm && atoi(pm) > 0 ? (uint32_t)atoi(pm) : TAP_PERIOD_MS;
    T.t0 = lv_tick_get();
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, taps_read);
    return T.n;
}
#endif

#define BOOT_TICK_MS 10
#define BOOT_HOLD_MS 300                /* the bar's last glide, then Home (or Setup) */
static struct { lv_obj_t *scr; lv_timer_t *t; int k; bool drawn; } BOOT;
static void boot_step(lv_timer_t *t);
static void boot_drawn(lv_event_t *e);

void ui_init(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(scr, lv_color_white(), 0);
    lv_obj_set_scrollable(scr, false);

    units_cfg_t uc;                                             /* before anything formats a value */
    units_cfg_load(&uc);
    units_set(&uc);

    ui_boot_create(scr);                                        /* the first frame: the boot screen */
    ui_boot_progress(0, "Loading Home");
    BOOT.scr = scr;
    lv_display_add_event_cb(lv_display_get_default(), boot_drawn, LV_EVENT_REFR_READY, NULL);
    BOOT.t = lv_timer_create(boot_step, BOOT_TICK_MS, NULL);
}

/* ---------------------------------------------------------------- boot
 * One stage per tick under the boot screen, each only after a frame was drawn (boot_drawn):
 * a stage that creates timers restarts lv_timer_handler()'s list ahead of the display refresh. */
static void boot_drawn(lv_event_t *e) { (void)e; BOOT.drawn = true; }

static void stage_sky_home(lv_obj_t *scr)
{
    U.sky = lv_image_create(scr);
    lv_obj_set_pos(U.sky, 0, 0);
    ui_cover(U.sky);                    /* the screen's own fill under it is never drawn */
    U.st.theme = SKY_COUNT;
    alert_reset(&U.st.aqi_rail);

    U.tv = lv_tileview_create(scr);
    lv_obj_remove_style_all(U.tv);
    lv_obj_set_size(U.tv, UI_W, UI_H);
    lv_obj_set_scrollbar_mode(U.tv, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < UI_PAGES; i++) {
        const int col = ui_page_col((ui_page_t)i);
        U.tiles[i] = lv_tileview_add_tile(U.tv, (uint8_t)col, 0, col == 0 ? LV_DIR_RIGHT : col == UI_PAGES - 1 ? LV_DIR_LEFT : LV_DIR_HOR);
        lv_obj_set_scrollbar_mode(U.tiles[i], LV_SCROLLBAR_MODE_OFF);
    }
    lv_obj_add_event_cb(U.tv, on_page, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(U.tv, on_scroll_begin, LV_EVENT_SCROLL_BEGIN, NULL);

    ui_home_create(U.tiles[0]);
}

static void stage_pages_done(lv_obj_t *scr)
{
    for (int i = 0; i < UI_PAGES; i++)                            /* the pages' glass: tinted from their background */
        ui_glass_root(U.tiles[i], i == PAGE_SETTINGS ? &g_data_bg : &U.sky_buf);
    lv_tileview_set_tile(U.tv, U.tiles[PAGE_HOME], LV_ANIM_OFF);  /* Home is the second column */
    ui_detail_create(scr);              /* pushed over the tiles, under the status bar */
}

static void stage_status(lv_obj_t *scr)
{
    build_status(scr);
    ui_night_create(scr, night_wake);   /* over everything, the status bar included */
    RF.tm = lv_timer_create(refresh_tick, 100, NULL);
    lv_timer_create(busy_tick, 250, NULL);
    lv_timer_pause(RF.tm);
}

static void stage_data(lv_obj_t *scr)
{
    (void)scr;
    refresh();
    clock_cb(NULL);
    lv_timer_create(clock_cb, 1000, NULL);
    lv_timer_create(refresh_cb, REFRESH_MS, NULL);
}

static void stage_setup(lv_obj_t *scr)
{
    if (!setup_done()) ui_setup_create(scr);                   /* a new display: setup takes over */
    ui_update_create(scr);                                     /* the system screen: over everything */
}

/* after the boot screen: input, and the simulator's debug switches (ui_env.h):
 *   UI_PERF=1         print render time per frame every 5 s
 *   UI_BENCH=1        page benchmark, then exit; UI_BENCH_S = Home idle seconds, UI_BENCH_BIG logs large draws
 *   UI_PAGE=n         start on page n (ui_page_t)
 *   UI_DETAIL ...     open a metric detail page (ui_detail_debug)
 *   UI_NIGHT=1|red    open the night clock (red tone)
 *   UI_TAPS, UI_TAP_MS  scripted taps / drags
 *   UI_HOME_IDLE_MS   Home pill idle timeout
 *   UI_HOME_TIMEOUT_MS  back to Home after this long without a touch (0: never)
 *   UI_SNAPSHOT=path  write a PNG of the screen and exit; UI_SNAP_MS = delay after the taps
 *   UI_BOOT=hold      keep the boot screen up */
static void boot_finish(void)
{

    const char *perf = ui_env("UI_PERF");
    if (perf && *perf == '1') {
        lv_display_add_event_cb(lv_display_get_default(), perf_cb, LV_EVENT_RENDER_START, NULL);
        lv_display_add_event_cb(lv_display_get_default(), perf_cb, LV_EVENT_RENDER_READY, NULL);
    }

    const char *bench = ui_env("UI_BENCH");
    if (bench && *bench == '1') lv_timer_create(bench_cb, 50, NULL);

    const char *pg = ui_env("UI_PAGE");
    if (pg) {
        int p = atoi(pg);
        if (p >= 0 && p < UI_PAGES) {
            lv_tileview_set_tile(U.tv, U.tiles[p], LV_ANIM_OFF);
            U.page = p;
            set_dots(p);
            life_pause(p != 0);
        }
    }

    ui_detail_debug();
    const char *nd = ui_env("UI_NIGHT");
    if (nd && *nd && *nd != '0') {
        if (!strcmp(nd, "red")) { display_cfg_t c; display_cfg_load(&c); c.night_tone = 1; display_cfg_save(&c); }
        night_open(false);
    }

#if HELIA_SIM && LV_USE_SNAPSHOT && LV_USE_LODEPNG
    int taps = taps_start(ui_env("UI_TAPS"));
#endif
    for (lv_indev_t *in = lv_indev_get_next(NULL); in; in = lv_indev_get_next(in))
        if (lv_indev_get_type(in) == LV_INDEV_TYPE_POINTER) {
            lv_indev_set_scroll_limit(in, SWIPE_LIMIT_PX);
            lv_indev_add_event_cb(in, on_indev_press, LV_EVENT_PRESSED, NULL);
            lv_indev_add_event_cb(in, on_indev_release, LV_EVENT_RELEASED, NULL);
        }
    const char *hs = ui_env("UI_HOME_IDLE_MS");
    if (hs && atoi(hs) > 0) g_home_idle_ms = (uint32_t)atoi(hs);
    const char *ht = ui_env("UI_HOME_TIMEOUT_MS");
    if (ht && *ht) g_home_timeout_ms = (uint32_t)atoi(ht);
    lv_timer_create(home_idle_cb, 250, NULL);
#if HELIA_SIM && LV_USE_SNAPSHOT && LV_USE_LODEPNG
    const char *snap = ui_env("UI_SNAPSHOT");
    if (snap && *snap) {
        const char *sd = ui_env("UI_SNAP_MS");
        int32_t at = (sd ? atoi(sd) : 300) + taps * (int32_t)T.period;   /* negative: before the script ends */
        lv_timer_t *t = lv_timer_create(snapshot_cb, (uint32_t)LV_MAX(at, 1), (void *)snap);
        lv_timer_set_repeat_count(t, 1);
    }
#endif
}

static void stage_forecast(lv_obj_t *scr) { (void)scr; ui_forecast_create(U.tiles[1]); }
static void stage_outside(lv_obj_t *scr)  { (void)scr; ui_outside_create(U.tiles[2]); }
static void stage_bedroom(lv_obj_t *scr)  { (void)scr; ui_bedroom_create(U.tiles[3]); }
static void stage_settings(lv_obj_t *scr) { (void)scr; ui_settings_create(U.tiles[PAGE_SETTINGS]); }

static const struct { void (*run)(lv_obj_t *scr); const char *next; } STAGES[] = {
    {stage_sky_home, "Loading the forecast"},
    {stage_forecast, "Loading outside"},
    {stage_outside, "Loading the bedroom"},
    {stage_bedroom, "Loading settings"},
    {stage_settings, "Loading history"},
    {stage_pages_done, "Getting ready"},
    {stage_status, "Reading the sensors"},
    {stage_data, "Almost ready"},
    {stage_setup, "Ready"},
};
#define N_STAGES (int)(sizeof(STAGES) / sizeof(STAGES[0]))

static void boot_step(lv_timer_t *t)
{
    if (!BOOT.drawn) return;                                   /* a frame first */
    BOOT.drawn = false;
    if (BOOT.k < N_STAGES) {
        const uint32_t t0 = lv_tick_get();
        STAGES[BOOT.k].run(BOOT.scr);
        LV_LOG_USER("boot stage %d: %u ms", BOOT.k, (unsigned)lv_tick_elaps(t0));
        BOOT.k++;
        ui_boot_progress(BOOT.k * 100 / N_STAGES, STAGES[BOOT.k - 1].next);
        ui_boot_raise();                                       /* above what the stage built */
        if (BOOT.k == N_STAGES) lv_timer_set_period(t, BOOT_HOLD_MS);   /* the bar reaches the end */
        lv_timer_reset(t);
        return;
    }
    lv_timer_delete(t);
    BOOT.t = NULL;
    lv_display_remove_event_cb_with_user_data(lv_display_get_default(), boot_drawn, NULL);
    const char *hold = ui_env("UI_BOOT");                      /* UI_BOOT=hold keeps it up */
    if (!(hold && !strcmp(hold, "hold"))) ui_boot_close();
    LV_LOG_USER("boot done: %u ms", (unsigned)lv_tick_get());
    boot_finish();
}
