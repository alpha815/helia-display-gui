/*
 * mock_climate.c  -  Simulated sensor data
 */
#include "climate_model.h"
#include "platform_hooks.h"
#include "mock_fixture.h"
#include "metric_defs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <pthread.h>
#include <unistd.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---------------------------------------------------------------- fixture clock */
static time_t local_at(int y, int mo, int d, int h, int mi)
{
    struct tm tm = {0};
    tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d; tm.tm_hour = h; tm.tm_min = mi; tm.tm_isdst = -1;
    return mktime(&tm);
}
time_t mock_fixture_t0(void) { static time_t t; if (!t) t = local_at(2026, 12, 6, 11, 8); return t; }
time_t mock_fixture_midnight(void) { static time_t t; if (!t) t = local_at(2026, 12, 6, 0, 0); return t; }
double mock_minute_of_day(time_t t) { struct tm tm; mock_localtime(t, &tm); return tm.tm_hour * 60.0 + tm.tm_min + tm.tm_sec / 60.0; }
int mock_day_index(time_t t) { return (int)floor((double)(t - mock_fixture_midnight()) / 86400.0); }
const char *mock_sim_wx(void) { const char *s = getenv("SIM_WX"); return (s && *s) ? s : NULL; }

bool mock_offline(const char *src)
{
    const char *s = getenv("SIM_OFFLINE");
    if (!s || !*s) return false;
    /* SIM_OFFLINE_FOR=n: back online after n seconds */
    const char *f = getenv("SIM_OFFLINE_FOR");
    static time_t first;
    if (!first) first = platform_time();
    if (f && *f && platform_time() - first >= atoi(f)) return false;
    size_t n = strlen(src);
    for (const char *p = s; (p = strstr(p, src)) != NULL; p += n)
        if ((p == s || p[-1] == ',') && (p[n] == 0 || p[n] == ',')) return true;
    return false;
}

bool mock_outair(void) { const char *s = getenv("SIM_OUTAIR"); return s && *s == '1'; }
bool mock_raingauge(void) { const char *s = getenv("SIM_RAINGAUGE"); return s && *s == '1'; }

/* ---------------------------------------------------------------- generators */
static double wave(time_t t, double a, double b)
{
    double m = (double)(t - mock_fixture_t0()) / 60.0;
    return a * sin(m * 0.37) + b * sin(m * 1.13 + 1);
}

static double g_co2(time_t t)
{
    double m = mock_minute_of_day(t);
    int d = mock_day_index(t);
    double night = m >= 1380 ? m - 1380 : m < 410 ? m + 60 : -1;          /* overnight build-up 23:00 → 06:50 */
    int nd = m >= 1380 ? d : d - 1;
    double pk = nd == -1 ? 1180 : 1100 + 70 * sin(nd * 2.1 + 1.2);
    static double force = -1;                                             /* SIM_CO2_PEAK=2600: a stuffier night */
    if (force < 0) { const char *e = getenv("SIM_CO2_PEAK"); force = e && *e ? atof(e) : 0; }
    if (force > 0) pk = force + (pk - 1180);
    double v;
    if (night >= 0) v = night <= 400 ? 700 + (pk - 700) * pow(night / 400, 1.25) : pk - (night - 400) * 0.9;
    else if (m < 450) v = pk - (pk - 600) * (m - 410) / 40;
    else if (m < 1140) v = 590 + 40 * sin(m / 95);
    else v = 590 + 130 * (m - 1140) / 240;
    return v + wave(t, 10, 7);
}

static double g_pm25(time_t t)
{
    double m = mock_minute_of_day(t);
    int d = mock_day_index(t);
    double cook = (0.8 + 0.4 * cos(d * 1.9)) * 40 * exp(-pow((m - 1170) / 22, 2));   /* evening spike 19:30 */
    static double k = -1;                                                 /* SIM_PM_SCALE=6: a smoky week */
    if (k < 0) { const char *e = getenv("SIM_PM_SCALE"); k = e && *e ? atof(e) : 1; }
    return fmax(1, (6.5 + 2 * sin(m / 200) - (m < 400 ? 2.5 : 0) + cook + wave(t, 0.8, 0.5)) * k);
}

static double g_out_t(time_t t)
{
    double m = mock_minute_of_day(t);
    int d = mock_day_index(t);
    double lo = 4.2 + 1.2 * sin(d * 1.7), hi = 9.4 + 1.0 * cos(d * 1.3), lo_n = 4.2 + 1.2 * sin((d + 1) * 1.7), v;
    if (m >= 360 && m <= 900) v = lo + (hi - lo) * (1 - cos(M_PI * (m - 360) / 540)) / 2;
    else {
        double s = m > 900 ? (m - 900) / 900 : (m + 540) / 900;
        v = hi - (hi - (m > 900 ? lo_n : lo)) * pow(s, 0.7);
    }
    return v + wave(t, 0.25, 0.15);
}
static double g_out_rh(time_t t) { return fmin(98, fmax(20, 96 - 4 * (g_out_t(t) - 6) + wave(t, 1.2, 0.8))); }
static double g_in_t(time_t t)
{
    double m = mock_minute_of_day(t);
    return 21.6 + 1.1 * sin((m - 780) / 1440 * 2 * M_PI) + (m > 1080 && m < 1380 ? 0.6 : 0) + wave(t, 0.08, 0.05);
}
static double g_in_rh(time_t t)
{
    double m = mock_minute_of_day(t);
    return 47 + 5 * sin((m - 300) / 1440 * 2 * M_PI) + (m < 410 || m > 1380 ? 3 : 0) + wave(t, 0.8, 0.5);
}
static double g_press(time_t t)
{
    double mm = (double)(t - mock_fixture_t0()) / 60.0;
    /* + a rise through the fixture morning */
    return 1013 + 5 * sin(mm / (1440 * 3.1) + 1.9) + 2.5 * sin(mm / (1440 * 1.2)) + 0.6 * sin(2 * M_PI * mock_minute_of_day(t) / 720)
         + 1.2 * tanh(mm / 120);
}
static double g_wind(time_t t)
{
    double mm = (double)(t - mock_fixture_t0()) / 60.0;
    return fmax(0, 9 + 6 * sin((mock_minute_of_day(t) - 480) / 1440 * 2 * M_PI) + 3 * fabs(sin(mm * 0.21)) + wave(t, 1.2, 0.8));
}
static double g_lux(time_t t)
{
    double m = mock_minute_of_day(t), rise = 7 * 60 + 51, set = 15 * 60 + 53;
    if (m <= rise || m >= set) return 0;
    return 20000 * pow(sin(M_PI * (m - rise) / (set - rise)), 1.4) * (0.85 + 0.15 * sin(m / 37));
}

/* the database's derived values */
static double heat_index(double tc, double rh)        /* NWS: Steadman / Rothfusz, blended to T when cool */
{
    double T = tc * 9 / 5 + 32, hi = 0.5 * (T + 61 + (T - 68) * 1.2 + rh * 0.094);
    if ((hi + T) / 2 >= 80) {
        hi = -42.379 + 2.04901523 * T + 10.14333127 * rh - 0.22475541 * T * rh - 0.00683783 * T * T - 0.05481717 * rh * rh
           + 0.00122874 * T * T * rh + 0.00085282 * T * rh * rh - 0.00000199 * T * T * rh * rh;
        if (rh < 13 && T >= 80 && T <= 112) hi -= ((13 - rh) / 4) * sqrt((17 - fabs(T - 95)) / 17);
        else if (rh > 85 && T >= 80 && T <= 87) hi += ((rh - 85) / 10) * ((87 - T) / 5);
    }
    double w = fmin(1, fmax(0, (tc - 10) / 10));
    return tc + w * ((hi - 32) * 5 / 9 - tc);
}
static double dew_point(double tc, double rh)        /* Magnus */
{
    double g = log(fmax(rh, 1) / 100) + 17.62 * tc / (243.12 + tc);
    return 243.12 * g / (17.62 - g);
}
/* linear interpolation over {lo, hi, aqi_lo, aqi_hi} breakpoints */
static double aqi_bp(double c, const double (*bp)[4], int n)
{
    for (int i = 0; i < n; i++)
        if (c <= bp[i][1]) return bp[i][2] + (bp[i][3] - bp[i][2]) * (fmax(c, bp[i][0]) - bp[i][0]) / (bp[i][1] - bp[i][0]);
    return 500;
}
static double aqi_from_pm25(double c)                  /* US EPA breakpoints */
{
    static const double bp[][4] = {{0, 12, 0, 50}, {12.1, 35.4, 51, 100}, {35.5, 55.4, 101, 150},
                                   {55.5, 150.4, 151, 200}, {150.5, 250.4, 201, 300}, {250.5, 500, 301, 500}};
    return aqi_bp(c, bp, 6);
}
static double aqi_from_pm10(double c)
{
    static const double bp[][4] = {{0, 54, 0, 50}, {55, 154, 51, 100}, {155, 254, 101, 150},
                                   {255, 354, 151, 200}, {355, 424, 201, 300}, {425, 604, 301, 500}};
    return aqi_bp(c, bp, 6);
}
/* CO2 on the same scale, so its levels line up: 1200 Stuffy ~ 101, 1600 Poor ~ 151 */
static double aqi_from_co2(double c)
{
    static const double bp[][4] = {{400, 800, 0, 50}, {800, 1200, 51, 100}, {1200, 1600, 101, 150},
                                   {1600, 2500, 151, 200}, {2500, 5000, 201, 300}};
    return aqi_bp(c, bp, 5);
}
/* stand-in for the bedroom node's own algorithm: the worst sub-index of PM2.5, PM4, PM10, CO2 */
static double aqi_indoor(double pm25, double pm4, double pm10, double co2)
{
    /* PM4 has no official scale: between PM2.5 and PM10 (PM2.5 breakpoints x 1.4) */
    return fmax(fmax(aqi_from_pm25(pm25), aqi_from_pm25(pm4 / 1.4)), fmax(aqi_from_pm10(pm10), aqi_from_co2(co2)));
}

/* fixture live values */
static const float FIX_LIVE[M_COUNT] = {
    [M_IN_TEMP] = 18.0f, [M_IN_HUM] = 45, [M_IN_CO2] = 420, [M_IN_PM25] = 5, [M_IN_PM10] = 30, [M_IN_PM1] = 20, [M_IN_PM4] = 11,
    [M_OUT_TEMP] = 8, [M_OUT_HUM] = 82, [M_OUT_PRESS] = 1018, [M_OUT_WIND] = 8, [M_OUT_WDIR] = 315, [M_OUT_GUST] = 14,
    [M_OUT_RAIN] = 0, [M_OUT_LUX] = 14000,
};

/* raw generator per base metric */
static double raw(metric_id_t m, time_t t)
{
    switch (m) {
    case M_IN_CO2:   return g_co2(t);
    case M_IN_PM25:  return g_pm25(t);
    case M_IN_PM10:  return g_pm25(t) * 1.45 + 2.5;
    case M_IN_PM1:   return g_pm25(t) * 0.62;
    case M_IN_PM4:   return g_pm25(t) * 1.12 + 0.5;
    case M_IN_TEMP:  return g_in_t(t);
    case M_IN_HUM:   return g_in_rh(t);
    case M_OUT_TEMP: return g_out_t(t);
    case M_OUT_HUM:  return g_out_rh(t);
    case M_OUT_PRESS: return g_press(t);
    case M_OUT_WIND: return g_wind(t);
    case M_OUT_GUST: return g_wind(t) * 1.5 + 2;
    /* outdoor air node: background with an evening bump */
    case M_OUT_PM25: return 16 + 6 * sin(2 * M_PI * (mock_minute_of_day(t) - 1080) / 1440) + wave(t, 2, 1.1);
    case M_OUT_PM10: return raw(M_OUT_PM25, t) * 1.6 + 4;
    case M_OUT_PM1:  return raw(M_OUT_PM25, t) * 0.68;
    case M_OUT_WDIR: {            /* NW prevailing; a daily swing and a 3-day drift; 315 at the fixture moment */
        double dt = (double)(t - mock_fixture_t0());
        double d = 315 + 20 * sin(dt / 5400.0) + 65 * sin(2 * M_PI * dt / 86400.0) + 45 * sin(2 * M_PI * dt / 280000.0);
        return fmod(d + 720, 360);
    }
    case M_OUT_RAIN: return 0;
    case M_OUT_LUX:  return g_lux(t);
    default:         return NAN;
    }
}

/* value at t: raw + offset so that the fixture moment shows exactly the fixture values;
 * derived metrics are computed from the corrected base values (as the database does) */
static double value(metric_id_t m, time_t t)
{
    static double off[M_COUNT], lux_k = 1;
    static bool init;
    if (!init) {
        init = true;
        for (int i = 0; i < M_COUNT; i++) {
            double r = raw((metric_id_t)i, mock_fixture_t0());
            bool fixed = i != M_OUT_LUX && i != M_OUT_WDIR && metric_def((metric_id_t)i)->src != SRC_OUT_AIR;
            off[i] = isfinite(r) && fixed ? FIX_LIVE[i] - r : 0;
        }
        /* light scales instead of shifting, so night stays at 0 lux */
        double r = raw(M_OUT_LUX, mock_fixture_t0());
        if (r > 0) lux_k = FIX_LIVE[M_OUT_LUX] / r;
    }
    if (m == M_OUT_LUX) return fmax(0, raw(m, t) * lux_k);
    switch (m) {
    case M_IN_AQI:   return aqi_indoor(value(M_IN_PM25, t), value(M_IN_PM4, t), value(M_IN_PM10, t), value(M_IN_CO2, t));
    case M_OUT_AQI:  return aqi_from_pm25(value(M_OUT_PM25, t));
    case M_IN_HEAT:  return heat_index(value(M_IN_TEMP, t), value(M_IN_HUM, t));
    case M_OUT_HEAT: return heat_index(value(M_OUT_TEMP, t), value(M_OUT_HUM, t));
    case M_OUT_DEW:  return dew_point(value(M_OUT_TEMP, t), value(M_OUT_HUM, t));
    case M_OUT_WIND: case M_OUT_GUST: case M_OUT_LUX: case M_OUT_RAIN:
    case M_IN_PM25: case M_IN_PM10: case M_IN_PM1: case M_IN_PM4: case M_OUT_PM25: case M_OUT_PM10: case M_OUT_PM1:
                     return fmax(0, raw(m, t) + off[m]);
    default:         return raw(m, t) + off[m];
    }
}

/* ---------------------------------------------------------------- API */
/* each source reports on its own cadence; SIM_OFFLINE stops one 17 min ago
 * (a DB outage freezes everything at the last successful read) */
static time_t last_report(metric_src_t src, time_t now)
{
    static const char *const KEY[SRC_COUNT] = {"bedroom", "station", "outair"};
    static const int PERIOD[SRC_COUNT] = {30, 60, 60};
    time_t t = now - now % PERIOD[src];
    if (mock_offline(KEY[src]) || mock_offline("db")) t -= MOCK_OFFLINE_S;
    return t;
}

esp_err_t climate_get_live(live_snapshot_t *out)
{
    time_t now = platform_time();
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < M_COUNT; i++) out->v[i] = NAN;
    if (sim_source("db") < 3) return ESP_OK;                     /* nothing read yet */
    for (int i = 0; i < M_COUNT; i++) {
        metric_src_t src = metric_def((metric_id_t)i)->src;
        if (src == SRC_OUT_AIR && !mock_outair()) continue;      /* not installed: never reported */
        if (i == M_OUT_RAIN && !mock_raingauge()) continue;     /* no rain gauge unless SIM_RAINGAUGE */
        time_t t = last_report(src, now);
        out->v[i] = (float)value((metric_id_t)i, t);
        out->ok[i] = isfinite(out->v[i]);
        out->t[i] = out->ok[i] ? t : 0;
    }
    /* SIM_CO2=1650 / SIM_PM25=60: force bedroom air for alert previews */
    const char *e = getenv("SIM_CO2");
    if (e && *e && out->ok[M_IN_CO2]) out->v[M_IN_CO2] = (float)atof(e);
    e = getenv("SIM_PM25");
    if (e && *e && out->ok[M_IN_PM25]) {
        float pm = (float)atof(e);
        out->v[M_IN_PM25] = pm;
        out->v[M_IN_PM10] = pm * 1.45f + 2.5f;
        out->v[M_IN_PM1] = pm * 0.62f;
        out->v[M_IN_PM4] = pm * 1.12f + 0.5f;
    }
    e = getenv("SIM_OUT_PM25");                                  /* the outdoor sensor (with SIM_OUTAIR=1) */
    if (e && *e && out->ok[M_OUT_PM25]) {
        out->v[M_OUT_PM25] = (float)atof(e);
        out->v[M_OUT_PM10] = out->v[M_OUT_PM25] * 1.6f + 4;
        out->v[M_OUT_PM1] = out->v[M_OUT_PM25] * 0.68f;
        out->v[M_OUT_AQI] = (float)aqi_from_pm25(out->v[M_OUT_PM25]);
    }
    if (out->ok[M_IN_AQI])
        out->v[M_IN_AQI] = (float)aqi_indoor(out->v[M_IN_PM25], out->v[M_IN_PM4], out->v[M_IN_PM10], out->v[M_IN_CO2]);
    /* SIM_WX theme preview: the station agrees with the previewed weather */
    float wt = mock_sim_wx_temp();
    if (isfinite(wt)) {
        out->v[M_OUT_TEMP] = wt;
        out->v[M_OUT_HEAT] = (float)heat_index(wt, out->v[M_OUT_HUM]);
        out->v[M_OUT_DEW] = (float)dew_point(wt, out->v[M_OUT_HUM]);
    }
    out->updated = mock_offline("db") ? now - MOCK_OFFLINE_S : now;
    return ESP_OK;
}

esp_err_t climate_get_stats(metric_id_t m, metric_stats_t *out)
{
    if (sim_source("db") < 3) {
        *out = (metric_stats_t){.ok = false, .today_min = NAN, .today_max = NAN, .ago_24h = NAN, .ago_3h = NAN, .today_sum = NAN};
        return ESP_ERR_NOT_FOUND;
    }
    time_t now = platform_time();
    struct tm tm;
    mock_localtime(now, &tm);
    time_t mid = now - (tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec);
    double mn = INFINITY, mx = -INFINITY, sum = 0;
    for (time_t t = mid; t <= now; t += 600) {
        double v = value(m, t);
        mn = fmin(mn, v); mx = fmax(mx, v); sum += v * 600 / 3600.0;
    }
    double vn = value(m, now);            /* include the live value */
    mn = fmin(mn, vn); mx = fmax(mx, vn);
    out->ok = true;
    out->today_min = (float)mn;
    out->today_max = (float)mx;
    out->ago_24h = (float)value(m, now - 86400);
    out->ago_3h = (float)value(m, now - 3 * 3600);
    out->today_sum = m == M_OUT_RAIN ? (float)sum : NAN;
    return ESP_OK;
}

/* the bearing of the summed unit vectors: 350 deg and 10 deg average to 0, not 180 */
static double circ_deg(double sx, double sy)
{
    return fmod(atan2(sx, sy) * 180 / M_PI + 360, 360);
}

static double window_mean(metric_id_t m, time_t end, uint32_t step)
{
    int k = step >= 1800 ? 6 : step >= 300 ? 3 : 1;
    double s = 0, sx = 0, sy = 0;
    for (int j = 0; j < k; j++) {
        double v = value(m, end - (time_t)(j * step / k));
        s += v;
        sx += sin(v * M_PI / 180); sy += cos(v * M_PI / 180);
    }
    if (m == M_OUT_WDIR) return circ_deg(sx, sy);      /* directions: circular mean */
    return s / k;
}

/* SIM_SERIES_MS=<ms>: answer from another thread after that delay (unset: inline) */
#ifndef _WIN32
typedef struct { series_t *s; series_cb_t cb; void *user; unsigned ms; } late_t;
static void *late_answer(void *arg)
{
    late_t *l = arg;
    usleep(l->ms * 1000u);
    l->cb(l->s, ESP_OK, l->user);
    free(l);
    return NULL;
}
#endif
static void answer(series_t *s, series_cb_t cb, void *user)
{
#ifndef _WIN32
    const char *e = getenv("SIM_SERIES_MS");
    late_t *l = e && atoi(e) > 0 ? malloc(sizeof(*l)) : NULL;
    if (l) {
        *l = (late_t){s, cb, user, (unsigned)atoi(e)};
        pthread_t th;
        if (pthread_create(&th, NULL, late_answer, l) == 0) { pthread_detach(th); return; }
        free(l);
    }
#endif
    cb(s, ESP_OK, user);
}

esp_err_t climate_query_series(metric_id_t m, range_t r, uint8_t periods_back, series_cb_t cb, void *user)
{
    if (sim_source("db") < 3) return ESP_ERR_NOT_FOUND;          /* refused: no callback */
    const uint32_t span = range_span_s(r), step = range_step_s(r);
    time_t now = platform_time() - (time_t)periods_back * span;
    series_t *s = calloc(1, sizeof(*s));
    if (!s) return ESP_ERR_NO_MEM;
    s->metric = m; s->range = r; s->periods_back = periods_back; s->step_s = step;

    if (r == RANGE_30D) {                         /* one point per local day: mean, min, max */
        s->n = 30;
        s->y = calloc(s->n, sizeof(float)); s->y_min = calloc(s->n, sizeof(float)); s->y_max = calloc(s->n, sizeof(float));
        struct tm tm;
        mock_localtime(now, &tm);
        time_t today = now - (tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec);
        for (int i = 0; i < 30; i++) {
            time_t ds = today - (time_t)(29 - i) * 86400, de = ds + 86400 < now ? ds + 86400 : now;
            double sum = 0, mn = INFINITY, mx = -INFINITY, sx = 0, sy = 0;
            int n = 0;
            for (time_t t = ds + 900; t <= de; t += 1800, n++) {
                double v = value(m, t);
                sum += v; mn = fmin(mn, v); mx = fmax(mx, v);
                sx += sin(v * M_PI / 180); sy += cos(v * M_PI / 180);
            }
            s->y[i] = (float)(n ? sum / n : NAN); s->y_min[i] = (float)mn; s->y_max[i] = (float)mx;
            if (m == M_OUT_WDIR && n) s->y[i] = s->y_min[i] = s->y_max[i] = (float)circ_deg(sx, sy);
        }
        s->t0 = today - 29 * 86400 + 43200;       /* noon of the first day */
        s->last_is_live = true;
    } else {                                      /* windows aligned to the clock + the live value */
        time_t e = now - (now % step);
        uint16_t full = (uint16_t)(span / step);
        s->last_is_live = now > e;
        s->n = full + (s->last_is_live ? 1 : 0);
        s->y = calloc(s->n, sizeof(float));
        s->t0 = e - (time_t)(full - 1) * step;
        /* the fixture's sensor outage: yesterday 15:00–15:45 (current period only) */
        time_t gap0 = mock_fixture_midnight() - 86400 + 15 * 3600, gap1 = gap0 + 45 * 60;
        for (uint16_t i = 0; i < full; i++) {
            time_t te = s->t0 + (time_t)i * step;
            bool gap = m == M_IN_CO2 && !periods_back && te > gap0 && te <= gap1 + (time_t)step;
            s->y[i] = gap ? NAN : (float)window_mean(m, te, step);
        }
        if (s->last_is_live) s->y[s->n - 1] = (float)value(m, now);
    }
    if (!s->y) { series_free(s); return ESP_ERR_NO_MEM; }
    answer(s, cb, user);
    return ESP_OK;
}

/* answers at once; SIM_REFRESH=fail (or SIM_OFFLINE=db): the refresh fails */
esp_err_t climate_refresh(refresh_cb_t cb, void *user)
{
    const char *f = getenv("SIM_REFRESH");
    esp_err_t err = (f && !strcmp(f, "fail")) || mock_offline("db") || sim_source("db") < 3 ? ESP_ERR_TIMEOUT : ESP_OK;
    if (cb) cb(err, user);
    return ESP_OK;
}

void series_free(series_t *s)
{
    if (!s) return;
    free(s->y); free(s->y_min); free(s->y_max);
    free(s);
}

/* bins 2-minute samples */
esp_err_t climate_get_wind_rose(range_t r, wind_rose_t *out)
{
    if (!out || r >= RANGE_COUNT) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    out->range = r;
    if (sim_source("db") < 3) return ESP_ERR_NOT_FOUND;
    const time_t now = platform_time(), step = 120;
    double sum[WIND_SECTORS] = {0};
    uint32_t cnt[WIND_SECTORS] = {0}, calm = 0;
    for (time_t t = now - (time_t)range_span_s(r); t <= now; t += step) {
        double v = value(M_OUT_WIND, t), d = value(M_OUT_WDIR, t);
        if (!isfinite(v) || !isfinite(d)) continue;
        out->samples++;
        if (v < WIND_CALM_KMH) { calm++; continue; }
        int k = (int)floor(fmod(d + 360 + 11.25, 360) / 22.5) % WIND_SECTORS;
        int b = WIND_BANDS - 1;
        while (b > 0 && v < wind_band_from(b)) b--;
        out->band[k][b] += 1;
        sum[k] += v;
        cnt[k]++;
    }
    if (!out->samples) return ESP_ERR_NOT_FOUND;
    const float n = (float)out->samples;
    out->calm = calm / n;
    for (int k = 0; k < WIND_SECTORS; k++) {
        out->freq[k] = cnt[k] / n;
        for (int b = 0; b < WIND_BANDS; b++) out->band[k][b] /= n;
        out->mean_kmh[k] = cnt[k] ? (float)(sum[k] / cnt[k]) : NAN;
        if (out->freq[k] > out->freq[out->prevailing]) out->prevailing = (uint8_t)k;
    }
    out->ok = true;
    return ESP_OK;
}

/* SIM_DB_TOKEN=missing: no token configured (the database answers 401) */
void climate_get_db_status(db_status_t *out)
{
    memset(out, 0, sizeof(*out));
    const time_t now = platform_time();
    static time_t t0;
    if (!t0) t0 = now;
    const char *tk = getenv("SIM_DB_TOKEN");
    const bool no_token = (tk && !strcmp(tk, "missing")) || !keys_saved(KEY_INFLUX);
    snprintf(out->url, sizeof(out->url), "http://192.168.1.20:8086");
    snprintf(out->org, sizeof(out->org), "home");
    snprintf(out->bucket, sizeof(out->bucket), "climate");
    out->poll_s = 30;
    out->connected = !mock_offline("db") && !no_token;
    if (sim_firstboot()) {                                       /* a new display: from nothing */
        const int st = sim_source("db");
        wifi_status_t w;
        wifi_get_status(&w);
        out->connected = st >= 2;
        out->q_ok = out->connected ? (uint32_t)st : 0;
        if (out->connected) { out->latency_ms = 21; out->last_ok = now; }
        else if (!w.connected) snprintf(out->last_error, sizeof(out->last_error), "No network yet");
        else if (no_token) snprintf(out->last_error, sizeof(out->last_error), "401 Unauthorized: no token configured");
        return;
    }
    out->q_ok = 1840 + (uint32_t)((now - t0) / 30) * 4;
    out->q_fail = out->connected ? 3 : 3 + (uint32_t)(MOCK_OFFLINE_S / 30) * 4;
    if (out->connected) {
        out->latency_ms = 18 + (uint32_t)(now % 7);
        out->last_ok = now - now % 30;
    } else {
        out->last_ok = now - MOCK_OFFLINE_S;
        snprintf(out->last_error, sizeof(out->last_error), no_token ? "401 Unauthorized: no token configured"
                                                                    : "Connection timed out after 5 s");
    }
}
