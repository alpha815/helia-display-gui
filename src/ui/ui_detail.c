/*
 * ui_detail.c  -  Metric detail page
 */
#include "ui_env.h"
#include "ui_series.h"
#include "ui_detail.h"
#include "ui_priv.h"
#include "ui_comp.h"
#include "ui_sky.h"
#include "metric_defs.h"
#include "lvgl_private.h"   /* the fill image is a draw buf: drop it before freeing */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* chart card geometry (card coords) */
#define CW 1216
#define CH 540
#define PL 84
#define PR (D.pr)                     /* the plot's right edge: narrower on the wind page */
#define PR_FULL (CW - 156)                /* room at the right for "Very unhealthy" */
#define PR_WIND 700
#define PT 92
#define PB (CH - 112)
#define MAXP 200

/* wind rose (wind page only), right of the speed chart */
#define RCX 962
#define RCY 262
#define RR 150                       /* the outermost ring */
#define R0 34                        /* calm hub */

#define NAVY_TXT 0x1B2A4A
#define OPA_CARD 18                  /* data screen: quieter glass (.07) */

static const char *const RANGE_KEY[RANGE_COUNT] = {"1H", "6H", "24H", "7D", "30D"};
static const char *const RANGE_NAME[RANGE_COUNT] = {"hour", "6 hours", "24 hours", "7 days", "30 days"};
static const char *const PAGE_NAME[] = {"Home", "Forecast", "Outside", "Bedroom", "Settings"};
/* speed bands of wind_rose_t: one hue, dim -> bright with speed */
#define BAND_RGB UI_WIND_BAND_RGB
/* metric switch: related metrics shown on one history page (particle sizes, humidity / dew point) */
#define NSZ 4
#define NGRP 3
static const struct { const char *title; metric_id_t m[NSZ]; const char *key[NSZ]; } SZ[NGRP] = {
    {"Particles", {M_IN_PM1, M_IN_PM25, M_IN_PM4, M_IN_PM10}, {"PM1", "PM2.5", "PM4", "PM10"}},
    {"Particles", {M_OUT_PM1, M_OUT_PM25, M_OUT_PM10, M_COUNT}, {"PM1", "PM2.5", "PM10", NULL}},
    {"Humidity", {M_OUT_HUM, M_OUT_DEW, M_COUNT, M_COUNT}, {"Humidity", "Dew point", NULL, NULL}},
};
static const char *const SECT[WIND_SECTORS] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                               "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
static const char *const SECT_NAME[WIND_SECTORS] = {
    "north", "north-north-east", "north-east", "east-north-east", "east", "east-south-east",
    "south-east", "south-south-east", "south", "south-south-west", "south-west",
    "west-south-west", "west", "west-north-west", "north-west", "north-north-west"};

static struct {
    const ui_state_t *s;
    bool open;
    metric_id_t m;
    range_t r;
    ui_page_t back;
    int at_req;                      /* debug: cursor index from UI_AT, -1 = the high */
    bool keep_cur;                   /* a data refresh: the cursor stays where the user put it */
    int32_t pr;                      /* PR */
    bool rose_on;                    /* the wind page: speed chart + direction rose */
    int sel;                         /* rose sector picked by a tap or a drag, -1 = none (the prevailing) */
    int rose_press_k;                /* the sector under the finger when it went down (-2: not on the rose) */
    wind_rose_t rose;

    lv_obj_t *root, *bg, *back_txt, *title;
    lv_obj_t *hd_icon, *hd_label, *val, *unit, *st_dot, *st_txt, *st_adv;
    lv_obj_t *stat_v[3], *stat_u[3], *stat_s[3];
    lv_obj_t *chart, *lg_sw, *lg_txt, *lg_prev, *seg[RANGE_COUNT], *seg_txt[RANGE_COUNT];
    lv_obj_t *plot;                  /* the chart's drawing, a child of the card under its widgets */
    lv_obj_t *bubble, *b_when, *b_val, *b_unit, *b_sub, *b_chip, *b_dot, *b_chip_txt;
    lv_obj_t *bottom, *rose_lg, *rose_lg_unit, *rose_lg_key[WIND_BANDS];
    lv_obj_t *sz, *sz_btn[NSZ], *sz_txt[NSZ];
    lv_obj_t *ref, *ref_icon;        /* refresh: asks the data layer now, like a pull on Home */
    lv_timer_t *ref_t;
    lv_draw_buf_t *fill, *bg_buf;

    /* data */
    int n, np, pending;
    uint32_t gen;                    /* bumped per load and on close: older answers are dropped */
    bool daily, ok;
    float y[MAXP], lo[MAXP], hi[MAXP], heat[MAXP], py[MAXP], dir[MAXP];
    float x[MAXP], px[MAXP];         /* card x of each point */
    time_t t[MAXP];
    float amin, amax;
    int hi_i, lo_i, cur;
    bool show_wait;                  /* opened, shown when its data is in (one full frame, not two) */
    bool switching;                  /* a size picked: the chart changes to `want` once its data is in */
    metric_id_t want;
    lv_timer_t *show_t;
    float avg, avg_prev;
} D;

/* ---------------------------------------------------------------- helpers */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static void tm_of(time_t t, struct tm *out)
{
#ifdef _WIN32
    localtime_s(out, &t);
#else
    localtime_r(&t, out);
#endif
}

static const metric_def_t *DEF(void) { return metric_def(D.m); }

/* "1,180" / "17.4" with the metric's decimals */
static void fmt_v(float v, char *b, size_t n)
{
    if (!isfinite(v)) { snprintf(b, n, "--"); return; }
    const int dec = metric_decimals(D.m);
    if (dec) { snprintf(b, n, "%.*f", dec, (double)v); return; }
    long iv = lroundf(v);
    if (labs(iv) >= 1000) snprintf(b, n, "%s%ld,%03ld", iv < 0 ? "-" : "", labs(iv) / 1000, labs(iv) % 1000);
    else snprintf(b, n, "%ld", iv);
}

/* the shown unit; a temperature just "°" */
static const char *unit_short(void)
{
    const char *u = metric_unit(D.m);
    return !strncmp(u, "\xC2\xB0", 2) ? "\xC2\xB0" : u;
}

/* when a point was: 30D "Tue 1 Dec", 7D "Sun 06:00", else "05:45" */
static void fmt_when(int i, char *b, size_t n)
{
    static const char *const WD[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *const MO[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    struct tm tm;
    tm_of(D.t[i], &tm);
    if (D.daily) snprintf(b, n, "%s %d %s", WD[tm.tm_wday], tm.tm_mday, MO[tm.tm_mon]);
    else {
        char hm[16];
        ui_fmt_hm(D.t[i], hm, sizeof(hm));
        if (D.r == RANGE_7D) snprintf(b, n, "%s %s", WD[tm.tm_wday], hm);
        else snprintf(b, n, "%s", hm);
    }
}

static float Yv(float v) { return PB - (v - D.amin) / (D.amax - D.amin) * (PB - PT); }

/* the level (or comfort level) that colours point i; NULL for own-hue metrics */
static const metric_level_t *level_at(int i)
{
    switch (DEF()->kind) {
    case MK_LEVEL:   return metric_level(D.m, D.daily ? D.y[i] : D.y[i]);
    case MK_COMFORT: return isfinite(D.heat[i]) ? comfort_level(D.heat[i]) : NULL;
    default:         return NULL;
    }
}
static uint32_t color_at(int i)
{
    const metric_level_t *l = level_at(i);
    return l ? l->rgb : DEF()->hue;
}
static uint32_t level_rgb_of_value(float v)
{
    const metric_level_t *l = metric_level(D.m, v);
    return l ? l->rgb : DEF()->hue;
}

/* ---------------------------------------------------------------- axis */
static float nice_step(float r)
{
    float p = powf(10, floorf(log10f(r / 5))), f = r / 5 / p;
    return (f < 1.5f ? 1 : f < 3.5f ? 2 : f < 7.5f ? 5 : 10) * p;
}

/* the grid step ticks() lays over a range */
static float tick_step(float r)
{
    return r > 100 ? nice_step(r) : r > 60 ? 20 : r > 30 ? 10 : r > 12 ? 5 : r > 4 ? 2 : nice_step(r);
}

static void axis(float hi, float lo)
{
    float a0, a1;
    /* the presets are in base units; another unit (except temperature, whose steps still
     * suit °F) takes the generic nice steps */
    const bool generic = metric_converted(D.m) && metric_def(D.m)->kind != MK_COMFORT && D.m != M_OUT_DEW;
    switch (generic ? M_COUNT : D.m) {
    case M_IN_CO2: a0 = 400; a1 = fmaxf(1600, ceilf((hi + 150) / 400) * 400); break;
    case M_IN_PM25: case M_IN_PM10: case M_IN_PM1: case M_IN_PM4: case M_OUT_PM25: case M_OUT_PM10: case M_OUT_PM1:
        a0 = 0; a1 = fmaxf(80, ceilf(hi * 1.15f / 20) * 20); break;
    case M_IN_AQI: case M_OUT_AQI: a0 = 0; a1 = fmaxf(150, ceilf(hi * 1.15f / 50) * 50); break;
    case M_IN_TEMP: case M_IN_HEAT: a0 = floorf((lo - 1) / 2) * 2; a1 = ceilf((hi + 1) / 2) * 2; break;
    case M_IN_HUM: a0 = fminf(20, floorf(lo / 10) * 10); a1 = fmaxf(80, ceilf(hi / 10) * 10); break;
    case M_OUT_HUM: a0 = fminf(20, floorf(lo / 10) * 10); a1 = 100; break;
    case M_OUT_WIND: case M_OUT_GUST: a0 = 0; a1 = fmaxf(20, ceilf((hi + 3) / 10) * 10); break;
    case M_OUT_RAIN: a0 = 0; a1 = fmaxf(2, ceilf(hi * 1.2f)); break;
    case M_OUT_TEMP: case M_OUT_HEAT: case M_OUT_DEW: case M_OUT_PRESS:
        a0 = floorf((lo - 2) / 5) * 5; a1 = ceilf((hi + 2) / 5) * 5; break;
    default: {
        /* at least the span the base-unit preset shows (20 km/h, 10 hPa, 2 mm), so a calm day
         * looks as calm in mph as in km/h */
        const float base = D.m == M_OUT_WIND || D.m == M_OUT_GUST ? 20 : D.m == M_OUT_PRESS ? 10
                         : D.m == M_OUT_RAIN ? 2 : 1;
        const float r = fmaxf(hi - lo, generic ? metric_conv_delta(D.m, base) : 1), st = nice_step(r);
        if (lo >= 0 && lo < st * 3) { a0 = 0; a1 = ceilf(fmaxf(hi * 1.05f, r) / st) * st; }
        else { a0 = floorf((lo - r * 0.1f) / st) * st; a1 = ceilf((hi + r * 0.1f) / st) * st; }
        const float ts = tick_step(a1 - a0);                     /* end on a grid line */
        a1 = a0 + ceilf((a1 - a0) / ts - 0.001f) * ts;
        break;
    }
    }
    /* whatever the preset, the data must fit (CO2 can dip under 400 outdoors-fresh) */
    if (lo < a0 || hi > a1) {
        float st = nice_step(fmaxf(a1, hi) - fminf(a0, lo));
        if (lo < a0) a0 = floorf(lo / st) * st;
        if (hi > a1) a1 = ceilf(hi / st) * st;
    }
    if (a1 <= a0) a1 = a0 + 1;
    D.amin = a0;
    D.amax = a1;
}

/* grid values: level metrics put their thresholds on the grid */
static int ticks(float *out, int max)
{
    int n = 0;
    const metric_def_t *d = DEF();
    out[n++] = D.amin;
    if (d->kind == MK_LEVEL) {
        for (int i = 1; i < d->n_levels && n < max - 1; i++)
            if (d->levels[i].from > D.amin && d->levels[i].from < D.amax) out[n++] = d->levels[i].from;
    } else {
        const float st = tick_step(D.amax - D.amin);
        for (float v = D.amin + st; v < D.amax - st * 0.01f && n < max - 1; v += st) out[n++] = v;
    }
    out[n++] = D.amax;
    return n;
}

/* ---------------------------------------------------------------- data */
static float x_of(time_t t)
{
    const time_t now = D.s->now, span = (time_t)range_span_s(D.r);
    return PL + (float)(t - (now - span)) / (float)span * (PR - PL);
}

/* conv: the metric's own values, shown converted (Settings > Units); not the heat index (it
 * classifies comfort in °C) nor the wind direction */
static void take(series_t *sr, float *y, float *lo, float *hi, float *x, int *n, bool prev, bool conv)
{
    *n = 0;
    if (!sr || !sr->y) return;
    const time_t now = D.s->now, span = (time_t)range_span_s(D.r);
    int k = sr->n < MAXP ? sr->n : MAXP;
    for (int i = 0; i < k; i++) {
        time_t t = sr->t0 + (time_t)i * (time_t)sr->step_s;
        if (prev) t += span;                                     /* the previous period, laid over this one */
        if (sr->last_is_live && i == sr->n - 1 && !prev) t = now;
        if (t > now) t = now;                                    /* today's daily point sits at "now" */
        y[i] = sr->y[i];
        if (lo) lo[i] = sr->y_min ? sr->y_min[i] : sr->y[i];
        if (hi) hi[i] = sr->y_max ? sr->y_max[i] : sr->y[i];
        if (conv) {
            y[i] = metric_conv(D.m, y[i]);
            if (lo) lo[i] = metric_conv(D.m, lo[i]);
            if (hi) hi[i] = metric_conv(D.m, hi[i]);
        }
        if (x) x[i] = x_of(t);
        if (!prev) D.t[i] = t;
    }
    *n = k;
}

static void loaded(void);

/* a load asks for up to four series and commits once all are in; user = the load's generation,
 * answers for an older load are dropped */
enum { Q_CUR, Q_PREV, Q_HEAT, Q_DIR, Q_COUNT };
static series_t *got[Q_COUNT];

static void set_metric(metric_id_t m);
static void commit(void)
{
    if (D.switching) {                                               /* the new size and its data: one redraw */
        D.switching = false;
        set_metric(D.want);
        D.cur = -1;                                                  /* the new size starts on its high */
    }
    D.n = D.np = 0;
    D.daily = D.r == RANGE_30D;
    for (int i = 0; i < MAXP; i++) D.heat[i] = D.dir[i] = NAN;
    int n;
    take(got[Q_CUR], D.y, D.lo, D.hi, D.x, &D.n, false, true);
    take(got[Q_PREV], D.py, NULL, NULL, D.px, &D.np, true, true);
    take(got[Q_HEAT], D.heat, NULL, NULL, NULL, &n, false, false);   /* same windows as the metric */
    take(got[Q_DIR], D.dir, NULL, NULL, NULL, &n, false, false);     /* circular means, same windows */
    for (int q = 0; q < Q_COUNT; q++) { series_free(got[q]); got[q] = NULL; }
    if (D.rose_on && climate_get_wind_rose(D.r, &D.rose) != ESP_OK) D.rose.ok = false;   /* cached per range */
    loaded();
}

static void park(int q, series_t *sr, void *user)
{
    if ((uint32_t)(uintptr_t)user != D.gen) { series_free(sr); return; }
    series_free(got[q]);
    got[q] = sr;                                                     /* NULL on error: no line */
    if (--D.pending == 0) commit();
}
static void cur_cb(series_t *sr, esp_err_t err, void *user)  { (void)err; park(Q_CUR, sr, user); }
static void prev_cb(series_t *sr, esp_err_t err, void *user) { (void)err; park(Q_PREV, sr, user); }
static void heat_cb(series_t *sr, esp_err_t err, void *user) { (void)err; park(Q_HEAT, sr, user); }
static void dir_cb(series_t *sr, esp_err_t err, void *user)  { (void)err; park(Q_DIR, sr, user); }

static void load(void)
{
    for (int q = 0; q < Q_COUNT; q++) { series_free(got[q]); got[q] = NULL; }
    const metric_id_t m = D.switching ? D.want : D.m;                /* a size switch loads the new size */
    const metric_def_t *d = metric_def(m);
    const bool comfort = d->kind == MK_COMFORT;
    D.pending = 2 + comfort + D.rose_on;
    void *g = (void *)(uintptr_t)++D.gen;
    ui_series_query(m, D.r, 0, cur_cb, g);
    ui_series_query(m, D.r, 1, prev_cb, g);
    if (comfort) ui_series_query(d->comfort_from, D.r, 0, heat_cb, g);   /* colours by the heat index */
    if (D.rose_on) ui_series_query(M_OUT_WDIR, D.r, 0, dir_cb, g);           /* the cursor's direction */
}

/* ---------------------------------------------------------------- fill image */
static const uint8_t BAYER4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static void render_fill(void)
{
    const int W = PR - PL + 1, H = PB - PT + 1;
    if (D.fill && D.fill->header.w != (uint32_t)W) { lv_image_cache_drop(D.fill); lv_draw_buf_destroy(D.fill); D.fill = NULL; }   /* plot width changed */
    if (!D.fill) D.fill = lv_draw_buf_create((uint32_t)W, (uint32_t)H, LV_COLOR_FORMAT_ARGB8888, 0);
    if (!D.fill) return;
    lv_draw_buf_clear(D.fill, NULL);
    const metric_def_t *d = DEF();
    const bool own = d->kind == MK_OWN;
    /* fill alpha: axis -> top of the plot (lighter for single-hue metrics) */
    float fa0 = own ? 0.05f : 0.08f, fa1 = own ? 0.26f : 0.40f;
    static uint32_t rowc[PB - PT + 1];
    static float rowa[PB - PT + 1];
    for (int r = 0; r < H; r++) {
        float yc = PT + r + 0.5f, o = clampf((PB - yc) / (PB - PT), 0, 1);
        rowa[r] = fa0 + fa1 * o;
        rowc[r] = d->kind == MK_LEVEL ? level_rgb_of_value(D.amin + o * (D.amax - D.amin)) : d->hue;
    }
    for (int cx = 0; cx < W; cx++) {
        float xx = PL + cx + 0.5f;
        int i = -1;
        for (int k = 0; k + 1 < D.n; k++)
            if (xx >= D.x[k] && xx <= D.x[k + 1]) { i = k; break; }
        if (i < 0) continue;
        float *top = D.daily ? D.hi : D.y;
        if (!isfinite(top[i]) || !isfinite(top[i + 1])) continue;       /* a gap breaks the fill */
        float f = D.x[i + 1] > D.x[i] ? (xx - D.x[i]) / (D.x[i + 1] - D.x[i]) : 0;
        float yt = Yv(top[i] + (top[i + 1] - top[i]) * f) - PT;
        float yb = D.daily ? Yv(D.lo[i] + (D.lo[i + 1] - D.lo[i]) * f) - PT : (float)H;
        uint32_t colc = d->kind == MK_COMFORT ? color_at(xx < (D.x[i] + D.x[i + 1]) / 2 ? i : i + 1) : 0;
        int r0 = (int)floorf(yt), r1 = (int)ceilf(yb);
        if (r0 < 0) r0 = 0;
        if (r1 > H) r1 = H;
        for (int r = r0; r < r1; r++) {
            float cov = clampf(r + 1 - yt, 0, 1) * clampf(yb - r, 0, 1);         /* AA top (and bottom) edge */
            uint32_t c = d->kind == MK_COMFORT ? colc : rowc[r];
            uint8_t *p = D.fill->data + (size_t)r * D.fill->header.stride + (size_t)cx * 4;
            p[0] = c & 0xFF; p[1] = (c >> 8) & 0xFF; p[2] = (c >> 16) & 0xFF;
            /* ordered dither: a smooth fade over a dark sky would band in RGB565 */
            float dz = (BAYER4[r & 3][cx & 3] + 0.5f) / 16.0f - 0.5f;
            p[3] = (uint8_t)clampf(rowa[r] * cov * 255 + dz * 6 * cov + 0.5f, 0, 255);
        }
    }
}

/* ---------------------------------------------------------------- drawing */
static void seg_line(lv_layer_t *ly, float x1, float y1, float x2, float y2, int32_t w, uint32_t rgb, lv_opa_t opa)
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(rgb);
    d.opa = opa;
    d.width = w;
    d.round_start = d.round_end = 1;
    d.p1.x = (int32_t)lroundf(x1); d.p1.y = (int32_t)lroundf(y1);
    d.p2.x = (int32_t)lroundf(x2); d.p2.y = (int32_t)lroundf(y2);
    lv_draw_line(ly, &d);
}

/* many strokes as one draw task: a point list, LV_DRAW_LINE_POINT_NONE between pieces that don't join */
#define PLINE_MAX 1400
static struct { lv_point_precise_t p[PLINE_MAX]; int n; } PLN;

static void pl_add(float x1, float y1, float x2, float y2)
{
    const lv_point_precise_t a = {(int32_t)lroundf(x1), (int32_t)lroundf(y1)}, b = {(int32_t)lroundf(x2), (int32_t)lroundf(y2)};
    const bool joins = PLN.n && PLN.p[PLN.n - 1].x == a.x && PLN.p[PLN.n - 1].y == a.y;
    if (PLN.n + 3 > PLINE_MAX) return;
    if (!joins) {
        if (PLN.n) { PLN.p[PLN.n].x = PLN.p[PLN.n].y = LV_DRAW_LINE_POINT_NONE; PLN.n++; }
        PLN.p[PLN.n++] = a;
    }
    PLN.p[PLN.n++] = b;
}

static void pl_draw(lv_layer_t *ly, int32_t w, uint32_t rgb, lv_opa_t opa)
{
    if (PLN.n >= 2) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color = lv_color_hex(rgb);
        d.opa = opa;
        d.width = w;
        d.round_start = d.round_end = 1;
        d.points = PLN.p;                     /* copied by lv_draw_line */
        d.point_cnt = (uint32_t)PLN.n;
        lv_draw_line(ly, &d);
    }
    PLN.n = 0;
}

static void disc(lv_layer_t *ly, float x, float y, float r, uint32_t rgb, lv_opa_t opa)
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = lv_color_hex(rgb);
    d.opa = opa;
    d.center.x = (int32_t)lroundf(x);
    d.center.y = (int32_t)lroundf(y);
    d.radius = (uint16_t)lroundf(r);
    d.width = d.radius;
    d.start_angle = 0;
    d.end_angle = 360;
    lv_draw_arc(ly, &d);
}

static void text(lv_layer_t *ly, const char *s, ui_weight_t w, int px, uint32_t rgb, lv_opa_t opa,
                 int32_t x, int32_t yc, lv_text_align_t align)
{
    const lv_font_t *f = ui_font(w, px);
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = s;
    d.text_local = 1;
    d.font = f;
    d.color = lv_color_hex(rgb);
    d.opa = opa;
    d.align = align;
    int32_t h = lv_font_get_line_height(f), x1 = align == LV_TEXT_ALIGN_RIGHT ? x - 200 : align == LV_TEXT_ALIGN_CENTER ? x - 100 : x;
    lv_area_t a = {x1, yc - h / 2, x1 + 200, yc - h / 2 + h};
    lv_draw_label(ly, &d, &a);
}

/* ---------------------------------------------------------------- wind rose */
/* a ring slice: compass degrees (0 = N, clockwise) a0..a1, radii r0..r1 (card coords + o) */
static void wedge(lv_layer_t *ly, int32_t ox, int32_t oy, float a0, float a1, float r0, float r1, uint32_t rgb, lv_opa_t opa)
{
    if (r1 - r0 < 0.75f) return;
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = lv_color_hex(rgb);
    d.opa = opa;
    d.center.x = ox + RCX;
    d.center.y = oy + RCY;
    d.radius = (uint16_t)lroundf(r1);
    d.width = (int32_t)LV_MAX(1, lroundf(r1 - r0));
    d.start_angle = (int32_t)lroundf(fmodf(a0 - 90 + 720, 360));        /* LVGL: 0 = east */
    d.end_angle = (int32_t)lroundf(fmodf(a1 - 90 + 720, 360));
    lv_draw_arc(ly, &d);
}

static void ring(lv_layer_t *ly, int32_t ox, int32_t oy, float r, int32_t w, uint32_t rgb, lv_opa_t opa)
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.color = lv_color_hex(rgb);
    d.opa = opa;
    d.center.x = ox + RCX;
    d.center.y = oy + RCY;
    d.radius = (uint16_t)lroundf(r);
    d.width = w;
    d.start_angle = 0;
    d.end_angle = 360;
    lv_draw_arc(ly, &d);
}

/* the share-of-time scale: the finest step of 5/10/20/25 % that needs at most 4 rings */
static float rose_top(float *step)
{
    static const float ST[] = {0.05f, 0.10f, 0.20f, 0.25f};
    float fmax = 0;
    for (int k = 0; k < WIND_SECTORS; k++) fmax = fmaxf(fmax, D.rose.freq[k]);
    int i = 0;
    while (i < 3 && ceilf(fmax / ST[i] - 0.001f) > 4) i++;
    *step = ST[i];
    return fmaxf(*step, ceilf(fmax / *step - 0.001f) * *step);
}

static float rose_r(float share, float top) { return R0 + share / top * (RR - R0); }

static void rose_draw(lv_layer_t *ly, int32_t ox, int32_t oy)
{
    char b[16];
    /* compass labels */
    for (int k = 0; k < WIND_SECTORS; k += 2) {
        float a = k * 22.5f * (float)M_PI / 180, rl = RR + 22;
        bool card = k % 4 == 0;
        text(ly, SECT[k], card ? UI_W700 : UI_W600, card ? 16 : 15, k ? UI_WHITE : 0xFF9A8A, card ? 230 : 150,
             ox + RCX + (int32_t)lroundf(rl * sinf(a)), oy + RCY - (int32_t)lroundf(rl * cosf(a)), LV_TEXT_ALIGN_CENTER);
    }
    if (!D.rose.ok) {
        ring(ly, ox, oy, RR, 1, UI_WHITE, 46);
        text(ly, "no direction data", UI_W500, 16, UI_WHITE, 153, ox + RCX, oy + RCY, LV_TEXT_ALIGN_CENTER);
        return;
    }
    float step, top = rose_top(&step);
    /* scale rings (the outermost solid) */
    for (float v = step; v <= top + 0.001f; v += step)
        ring(ly, ox, oy, rose_r(v, top), 1, UI_WHITE, v >= top - 0.001f ? 56 : 36);
    /* petals: bands stacked outward, a 2 px gap between them */
    for (int k = 0; k < WIND_SECTORS; k++) {
        const lv_opa_t opa = D.sel < 0 || D.sel == k ? LV_OPA_COVER : 90;
        float a0 = k * 22.5f - 9.5f, a1 = k * 22.5f + 9.5f, cum = 0;
        for (int bnd = 0; bnd < WIND_BANDS; bnd++) {
            float f = D.rose.band[k][bnd];
            if (f <= 0) continue;
            float ra = rose_r(cum, top) + (cum > 0 ? 2 : 0);
            cum += f;
            wedge(ly, ox, oy, a0, a1, ra, rose_r(cum, top), BAND_RGB[bnd], opa);
        }
    }
    /* ring labels stacked down the gap just east of S, over the petals */
    for (float v = step; v <= top + 0.001f; v += step) {
        float r = rose_r(v, top), a = 168.75f * (float)M_PI / 180;
        snprintf(b, sizeof(b), "%d%%", (int)lroundf(v * 100));
        text(ly, b, UI_W500, 14, UI_WHITE, 166, ox + RCX + (int32_t)lroundf(r * sinf(a)) + 4,
             oy + RCY - (int32_t)lroundf(r * cosf(a)) - 8, LV_TEXT_ALIGN_LEFT);
    }
    /* calm hub */
    disc(ly, ox + RCX, oy + RCY, R0 - 4, UI_WHITE, 26);
    snprintf(b, sizeof(b), "%d%%", (int)lroundf(D.rose.calm * 100));
    text(ly, b, UI_W700, 16, UI_WHITE, LV_OPA_COVER, ox + RCX, oy + RCY - 6, LV_TEXT_ALIGN_CENTER);
    text(ly, "calm", UI_W500, 14, UI_WHITE, 179, ox + RCX, oy + RCY + 10, LV_TEXT_ALIGN_CENTER);
    /* the cursor's moment (where the wind came from then) is drawn live: cursor_draw */
}

/* one stretch of the main line, split where its colour changes. Its pieces in colour want (any
 * colour: want = PIECE_ANY) go into the polyline; the colours seen are noted in cols. */
#define PIECE_ANY 0xFFFFFFFFu
static void line_piece(int32_t ox, int32_t oy, int i, float *ys, uint32_t want, uint32_t *cols, int *ncols)
{
    const metric_def_t *d = DEF();
    float x0 = D.x[i], x1 = D.x[i + 1], v0 = ys[i], v1 = ys[i + 1];
    float cut[16] = {0};
    int nc = 0;
    if (d->kind == MK_LEVEL) {                                     /* at each threshold crossed */
        for (int k = 1; k < d->n_levels && nc < 14; k++) {
            float th = d->levels[k].from;
            if ((v0 < th) != (v1 < th) && v1 != v0) cut[nc++] = (th - v0) / (v1 - v0);
        }
        for (int a = 0; a < nc; a++)
            for (int b = a + 1; b < nc; b++)
                if (cut[b] < cut[a]) { float tmp = cut[a]; cut[a] = cut[b]; cut[b] = tmp; }
    } else if (d->kind == MK_COMFORT && color_at(i) != color_at(i + 1)) {
        cut[nc++] = 0.5f;                                          /* halfway in time */
    }
    float f0 = 0;
    for (int c = 0; c <= nc; c++) {
        float f1 = c < nc ? cut[c] : 1, fm = (f0 + f1) / 2;
        float xa = x0 + (x1 - x0) * f0, xb = x0 + (x1 - x0) * f1;
        float ya = Yv(v0 + (v1 - v0) * f0), yb = Yv(v0 + (v1 - v0) * f1);
        uint32_t col = d->kind == MK_LEVEL ? level_rgb_of_value(v0 + (v1 - v0) * fm)
                     : d->kind == MK_COMFORT ? color_at(fm < 0.5f ? i : i + 1) : d->hue;
        if (want == PIECE_ANY || want == col) pl_add(ox + xa, oy + ya, ox + xb, oy + yb);
        if (cols) {
            int k = 0;
            while (k < *ncols && cols[k] != col) k++;
            if (k == *ncols && k < 16) cols[(*ncols)++] = col;
        }
        f0 = f1;
    }
}

/* everything but the cursor; a cursor move invalidates only its old and new areas (set_cursor) */
static void chart_static(lv_layer_t *ly, int32_t ox, int32_t oy)
{
    const metric_def_t *d = DEF();
    char b[32];

    /* grid + y labels */
    float tk[12];
    int nt = ticks(tk, 12);
    for (int i = 0; i < nt; i++) {
        float y = oy + Yv(tk[i]);
        bool base = tk[i] == D.amin;
        if (base) seg_line(ly, ox + PL, y, ox + PR, y, 1, UI_WHITE, 89);
        else {                                                     /* 4 on, 6 off: LVGL dashes a level line itself */
            lv_draw_line_dsc_t gd;
            lv_draw_line_dsc_init(&gd);
            gd.color = lv_color_white();
            gd.opa = 46;
            gd.width = 1;
            gd.dash_width = 4;
            gd.dash_gap = 6;
            gd.p1.x = ox + PL; gd.p2.x = ox + PR;
            gd.p1.y = gd.p2.y = (int32_t)lroundf(y);
            lv_draw_line(ly, &gd);
        }
        const float rng = D.amax - D.amin;
        long iv = d->kind == MK_LEVEL ? (long)floorf(tk[i]) : lroundf(tk[i]);
        if (d->kind != MK_LEVEL && rng < 4) snprintf(b, sizeof(b), "%.*f", rng < 0.8f ? 2 : 1, (double)tk[i]);   /* inHg */
        else if (labs(iv) >= 1000) snprintf(b, sizeof(b), "%ld,%03ld", iv / 1000, labs(iv) % 1000);
        else snprintf(b, sizeof(b), "%ld", iv);
        text(ly, b, UI_W500, 16, UI_WHITE, 204, ox + PL - 14, (int32_t)y, LV_TEXT_ALIGN_RIGHT);
    }
    /* level names at the right, in their colours */
    if (d->kind == MK_LEVEL)
        for (int i = 0; i < d->n_levels; i++) {
            float lo = fmaxf(d->levels[i].from, D.amin), hi = fminf(i + 1 < d->n_levels ? d->levels[i + 1].from : 1e9f, D.amax);
            if (hi - lo < (D.amax - D.amin) * 0.06f) continue;
            float y = oy + (Yv(lo) + Yv(hi)) / 2;
            disc(ly, ox + PR + 18, y, 5, d->levels[i].rgb, LV_OPA_COVER);
            text(ly, d->levels[i].name, UI_W600, 16, d->levels[i].rgb, LV_OPA_COVER, ox + PR + 30, (int32_t)y, LV_TEXT_ALIGN_LEFT);
        }

    /* fill */
    if (D.fill) {
        lv_draw_image_dsc_t id;
        lv_draw_image_dsc_init(&id);
        id.src = D.fill;
        lv_area_t a = {ox + PL, oy + PT, ox + PR, oy + PB};
        lv_draw_image(ly, &id, &a);
    }

    /* previous period: dashed white */
    float run = 0;
    for (int i = 0; i + 1 < D.np; i++) {
        if (!isfinite(D.py[i]) || !isfinite(D.py[i + 1])) continue;
        float xa = D.px[i], ya = Yv(D.py[i]), xb = D.px[i + 1], yb = Yv(D.py[i + 1]);
        float len = sqrtf((xb - xa) * (xb - xa) + (yb - ya) * (yb - ya)), s0 = 0;
        while (s0 < len) {
            float ph = fmodf(run + s0, 12), on = ph < 6, rest = on ? 6 - ph : 12 - ph, s1 = fminf(len, s0 + rest);
            if (on && s1 > s0) {
                float fa = s0 / len, fb = s1 / len;
                pl_add(ox + xa + (xb - xa) * fa, oy + ya + (yb - ya) * fa, ox + xa + (xb - xa) * fb, oy + ya + (yb - ya) * fb);
            }
            s0 = s1 + 0.001f;
        }
        run += len;
    }
    pl_draw(ly, 2, UI_WHITE, 115);                                 /* all the dashes: one task */

    /* the line (30D: the daily mean through its low-high band): the halo, then one polyline per colour */
    uint32_t cols[16];
    int nc = 0;
    for (int i = 0; i + 1 < D.n; i++)
        if (isfinite(D.y[i]) && isfinite(D.y[i + 1])) line_piece(ox, oy, i, D.y, PIECE_ANY, cols, &nc);
    pl_draw(ly, 7, 0x0F1A3C, 66);
    for (int c = 0; c < nc; c++) {
        for (int i = 0; i + 1 < D.n; i++)
            if (isfinite(D.y[i]) && isfinite(D.y[i + 1])) line_piece(ox, oy, i, D.y, cols[c], NULL, NULL);
        pl_draw(ly, 3, cols[c], LV_OPA_COVER);
    }

    /* "no data" over gaps */
    for (int i = 0; i < D.n; i++) {
        if (isfinite(D.y[i]) || D.daily) continue;
        int j = i;
        while (j + 1 < D.n && !isfinite(D.y[j + 1])) j++;
        float xa = i > 0 ? D.x[i - 1] : PL, xb = j + 1 < D.n ? D.x[j + 1] : PR;
        if (xb - xa > 40) text(ly, "no data", UI_W500, 14, UI_WHITE, 153, ox + (int32_t)((xa + xb) / 2), oy + PB - 18, LV_TEXT_ALIGN_CENTER);
        i = j;
    }

    /* x labels */
    static const int EVERY[RANGE_COUNT] = {10, 60, 180, 1440, 0};
    static const char *const WD[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *const MO[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    for (int i = 0; i < D.n; i++) {
        float x = D.x[i];
        if (i == D.n - 1) { text(ly, D.daily ? "Today" : "Now", UI_W500, 16, UI_WHITE, 204, ox + (int32_t)x, oy + PB + 28, LV_TEXT_ALIGN_CENTER); continue; }
        if (D.x[D.n - 1] - x < 64 || x - PL < 20) continue;
        struct tm tm;
        tm_of(D.t[i], &tm);
        if (D.daily) {
            if ((D.n - 1 - i) % 5) continue;
            snprintf(b, sizeof(b), "%d %s", tm.tm_mday, MO[tm.tm_mon]);
        } else {
            int mod = tm.tm_hour * 60 + tm.tm_min;
            if (mod % EVERY[D.r]) continue;
            if (D.r == RANGE_7D) snprintf(b, sizeof(b), "%s", WD[tm.tm_wday]);
            else ui_fmt_hm(D.t[i], b, sizeof(b));
        }
        text(ly, b, UI_W500, 16, UI_WHITE, 204, ox + (int32_t)x, oy + PB + 28, LV_TEXT_ALIGN_CENTER);
    }

    if (D.rose_on) rose_draw(ly, ox, oy);
}

/* the rose's marker (its handle): from the hub to the ring, at the picked sector while one is picked,
 * else where the wind came from at the cursor's moment */
static bool rose_mark(int i, float *x0, float *y0, float *x1, float *y1)
{
    if (!D.rose_on || !D.rose.ok) return false;
    float deg;
    if (D.sel >= 0) deg = D.sel * 22.5f;
    else if (i < 0 || i >= D.n || !isfinite(D.dir[i]) || !isfinite(D.y[i]) || D.y[i] < WIND_CALM_KMH) return false;
    else deg = D.dir[i];
    float a = deg * (float)M_PI / 180, sx = sinf(a), cy = cosf(a), re = RR + 2;
    *x0 = RCX + R0 * sx; *y0 = RCY - R0 * cy;
    *x1 = RCX + re * sx; *y1 = RCY - re * cy;
    return true;
}

static void cursor_draw(lv_layer_t *ly, int32_t ox, int32_t oy)
{
    float mx0, my0, mx1, my1;
    if (rose_mark(D.cur, &mx0, &my0, &mx1, &my1)) {
        seg_line(ly, ox + mx0, oy + my0, ox + mx1, oy + my1, 2, UI_WHITE, 153);
        disc(ly, ox + mx1, oy + my1, 9, UI_WHITE, LV_OPA_COVER);
        disc(ly, ox + mx1, oy + my1, 6.5f, DEF()->hue, LV_OPA_COVER);
    }
    if (D.cur >= 0 && D.cur < D.n && isfinite(D.y[D.cur])) {
        float x = ox + D.x[D.cur], yv = oy + Yv(D.y[D.cur]);
        float ytop = D.daily ? oy + Yv(D.hi[D.cur]) - 12 : yv + 9;
        seg_line(ly, x, ytop, x, oy + PB, 2, UI_WHITE, 153);
        disc(ly, x, yv, 10, UI_WHITE, LV_OPA_COVER);
        disc(ly, x, yv, 7.5f, color_at(D.cur), LV_OPA_COVER);
    }
}

static void plot_draw(lv_event_t *e)
{
    if (!D.ok) return;
    lv_layer_t *ly = lv_event_get_layer(e);
    lv_area_t co;
    lv_obj_get_coords(D.plot, &co);
    chart_static(ly, co.x1, co.y1);
    cursor_draw(ly, co.x1, co.y1);
}

/* the data, range, metric or rose pick changed: draw the chart again */
static void plot_redraw(void) { lv_obj_invalidate(D.plot); }

/* card-relative box, grown by the anti-aliasing and disc radius, then invalidated on the plot */
static void inval_box(float x0, float y0, float x1, float y1)
{
    lv_area_t co, a;
    lv_obj_get_coords(D.plot, &co);
    const int32_t m = 14;
    a.x1 = co.x1 + (int32_t)floorf(fminf(x0, x1)) - m;
    a.y1 = co.y1 + (int32_t)floorf(fminf(y0, y1)) - m;
    a.x2 = co.x1 + (int32_t)ceilf(fmaxf(x0, x1)) + m;
    a.y2 = co.y1 + (int32_t)ceilf(fmaxf(y0, y1)) + m;
    lv_obj_invalidate_area(D.plot, &a);
}

/* everything cursor_draw paints for point i */
static void inval_cursor(int i)
{
    if (i < 0 || i >= D.n || !isfinite(D.y[i])) return;
    float yv = Yv(D.y[i]), ytop = D.daily ? Yv(D.hi[i]) - 12 : yv + 9;
    inval_box(D.x[i], fminf(ytop, yv), D.x[i], fmaxf((float)PB, yv));
    float mx0, my0, mx1, my1;
    if (rose_mark(i, &mx0, &my0, &mx1, &my1)) inval_box(mx0, my0, mx1, my1);
}

/* ---------------------------------------------------------------- bubble */
static void place_bubble(void)
{
    if (D.cur < 0 || D.cur >= D.n || !isfinite(D.y[D.cur])) { lv_obj_set_hidden(D.bubble, true); return; }
    char b[48], v1[16], v2[16];
    const metric_level_t *l = level_at(D.cur);
    fmt_when(D.cur, b, sizeof(b));
    lv_label_set_text(D.b_when, b);
    if (D.daily) {
        fmt_v(D.hi[D.cur], v1, sizeof(v1));
        fmt_v(D.lo[D.cur], v2, sizeof(v2));
        lv_label_set_text_fmt(D.b_val, "\xE2\x86\x91%s \xE2\x86\x93%s", v1, v2);
        fmt_v(D.y[D.cur], v1, sizeof(v1));
        lv_label_set_text_fmt(D.b_sub, "average %s", v1);
    } else {
        fmt_v(D.y[D.cur], v1, sizeof(v1));
        lv_label_set_text(D.b_val, v1);
    }
    lv_label_set_text(D.b_unit, metric_unit(D.m));
    bool sub = D.daily;
    if (D.rose_on && isfinite(D.dir[D.cur]) && D.y[D.cur] >= metric_conv(D.m, WIND_CALM_KMH)) {     /* from where, then */
        int k = (int)floorf(fmodf(D.dir[D.cur] + 360 + 11.25f, 360) / 22.5f) % WIND_SECTORS;
        if (D.daily) { fmt_v(D.y[D.cur], v1, sizeof(v1)); lv_label_set_text_fmt(D.b_sub, "average %s \xC2\xB7 from %s", v1, SECT[k]); }
        else lv_label_set_text_fmt(D.b_sub, "from the %s", SECT_NAME[k]);
        sub = true;
    } else if (D.rose_on && !D.daily) {
        lv_label_set_text(D.b_sub, "calm");
        sub = true;
    }
    lv_obj_set_hidden(D.b_sub, !sub);
    lv_obj_set_hidden(D.b_chip, D.daily || !l);
    if (l && !D.daily) {
        lv_obj_set_style_bg_color(D.b_dot, lv_color_hex(l->rgb), 0);
        if (DEF()->kind == MK_COMFORT) lv_label_set_text_fmt(D.b_chip_txt, "Feels %.1f\xC2\xB0 \xC2\xB7 %s", (double)u_temp(D.heat[D.cur]), l->name);
        else lv_label_set_text(D.b_chip_txt, l->name);
    }
    lv_obj_set_hidden(D.bubble, false);
    lv_obj_update_layout(D.bubble);
    const int32_t bw = 236;
    float ay = Yv(D.daily ? D.hi[D.cur] : D.y[D.cur]);
    int32_t bx = (int32_t)clampf(D.x[D.cur] - bw / 2.0f, PL, PR - bw);
    int32_t lift = D.rose_on ? lv_obj_get_height(D.bubble) + 24 : D.daily ? 106 : 96;   /* wind: one line taller */
    int32_t by = (int32_t)fmaxf(70, ay - lift);
    lv_obj_set_pos(D.bubble, bx, by);
}

static void set_cursor(int i)
{
    if (i == D.cur) return;
    inval_cursor(D.cur);
    D.cur = i;
    inval_cursor(D.cur);
    place_bubble();                       /* the bubble is an object: LVGL redraws its old and new place */
}

static void set_bottom(void);

/* the rose alone, with its labels and handle: a pick redraws this box, not the whole plot */
static void rose_redraw(void) { inval_box(RCX - RR - 56, RCY - RR - 56, RCX + RR + 56, RCY + RR + 56); }

/* the sector at card point x, y: -1 the hub, -2 off the rose */
static int rose_sector(float x, float y)
{
    float dx = x - RCX, dy = y - RCY, d = sqrtf(dx * dx + dy * dy);
    if (d > RR + 34) return -2;
    if (d <= R0) return -1;
    float a = atan2f(dx, -dy) * 180 / (float)M_PI;
    return (int)floorf(fmodf(a + 360 + 11.25f, 360) / 22.5f) % WIND_SECTORS;
}

static void rose_pick(int k)
{
    if (k == D.sel) return;
    D.sel = k;
    set_bottom();
    rose_redraw();
}

/* A tap on a petal explains that sector below; the hub, or the same petal again, goes back. A drag
 * from there turns the handle: the sector under the finger is picked as it moves. */
static void rose_touch(float x, float y, bool down)
{
    const int k = rose_sector(x, y);
    if (down) {
        D.rose_press_k = k;
        if (k != -2) rose_pick(k == D.sel ? -1 : k);
    } else if (D.rose_press_k != -2 && k >= 0 && k != D.rose_press_k) {
        D.rose_press_k = k;                                          /* moved onto another petal */
        rose_pick(k);
    }
}

static void on_chart_touch(lv_event_t *e)
{
    lv_indev_t *in = lv_indev_active();
    if (!in || !D.ok || !D.n) return;
    lv_point_t p;
    lv_indev_get_point(in, &p);
    lv_area_t co;
    lv_obj_get_coords(D.chart, &co);
    float x = (float)(p.x - co.x1), y = (float)(p.y - co.y1);
    const bool down = lv_event_get_code(e) == LV_EVENT_PRESSED;
    if (D.rose_on && (x > PR + 40 || (!down && D.rose_press_k != -2))) {   /* a drag begun on the rose stays on it */
        if (D.rose.ok) rose_touch(x, y, down);
        return;
    }
    if (down) D.rose_press_k = -2;
    if (y < PT - 30 || y > PB + 44 || x < PL - 20 || x > PR + 20) return;
    if (down && D.sel >= 0) rose_pick(-1);       /* the line's cursor takes the handle back */
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < D.n; i++)
        if (isfinite(D.y[i]) && fabsf(D.x[i] - x) < bd) { bd = fabsf(D.x[i] - x); best = i; }
    if (best >= 0) set_cursor(best);
}

/* ---------------------------------------------------------------- header + summary */
static void set_header(void)
{
    const metric_def_t *d = DEF();
    const ui_state_t *s = D.s;
    char b[96], v[24];
    lv_label_set_text_fmt(D.hd_label, "%s \xC2\xB7 %s \xC2\xB7 now", d->title, d->group);
    const bool live = ui_live(s, D.m);
    fmt_v(s->live.ok[D.m] ? metric_conv(D.m, s->live.v[D.m]) : NAN, v, sizeof(v));
    lv_label_set_text(D.val, v);
    lv_label_set_text(D.unit, metric_unit(D.m));
    lv_obj_set_style_text_opa(D.val, live ? LV_OPA_COVER : UI_OPA_OFF, 0);

    const metric_level_t *l = NULL;
    const char *adv = NULL;
    b[0] = 0;
    if (!live) {
        ui_offline_text(s, D.m, b, sizeof(b));
    } else if (d->kind == MK_LEVEL) {
        l = metric_level(D.m, s->live.v[D.m]);
    } else if (d->kind == MK_COMFORT && ui_live(s, d->comfort_from)) {
        float h = s->live.v[d->comfort_from];
        l = comfort_level(h);
        snprintf(b, sizeof(b), "Feels like %.1f\xC2\xB0 \xC2\xB7 ", (double)u_temp(h));
    } else if (D.m == M_OUT_PRESS) {
        float a = s->st[M_OUT_PRESS].ago_3h, dlt = isfinite(a) ? s->live.v[M_OUT_PRESS] - a : 0;
        snprintf(b, sizeof(b), "%s", dlt > 1 ? "Rising \xC2\xB7 settled weather ahead" : dlt < -1 ? "Falling \xC2\xB7 unsettled weather ahead" : "Steady");
    } else if (D.m == M_OUT_WIND || D.m == M_OUT_GUST) {
        snprintf(b, sizeof(b), "%s", beaufort_name(s->live.v[D.m]));
        if (ui_live(s, M_OUT_WDIR) && s->live.v[D.m] >= WIND_CALM_KMH) {            /* and from where */
            int k = (int)floorf(fmodf(s->live.v[M_OUT_WDIR] + 360 + 11.25f, 360) / 22.5f) % WIND_SECTORS;
            size_t n = strlen(b);
            snprintf(b + n, sizeof(b) - n, " \xC2\xB7 from the %s", SECT_NAME[k]);
        }
    } else if (D.m == M_OUT_RAIN && s->st[M_OUT_RAIN].ok) {
        snprintf(b, sizeof(b), "%.*f %s today", u_rain_dec(), (double)u_rain(s->st[M_OUT_RAIN].today_sum), u_rain_unit());
    }
    if (l) {
        size_t k = strlen(b);
        snprintf(b + k, sizeof(b) - k, "%s", l->name);
        adv = l->advice;
    }
    lv_obj_set_hidden(D.st_dot, !l);
    if (l) lv_obj_set_style_bg_color(D.st_dot, lv_color_hex(l->rgb), 0);
    lv_label_set_text(D.st_txt, b);
    lv_obj_set_style_text_color(D.st_txt, lv_color_hex(live ? UI_WHITE : UI_WARN), 0);
    lv_obj_set_style_text_font(D.st_txt, ui_font(l ? UI_W600 : UI_W500, 22), 0);
    lv_obj_set_style_text_opa(D.st_txt, l || !live ? LV_OPA_COVER : UI_OPA_T2, 0);
    lv_obj_set_hidden(D.st_adv, !adv);
    if (adv) lv_label_set_text_fmt(D.st_adv, "\xC2\xB7 %s", adv);
}

static void set_stats(void)
{
    char b[32];
    float vs[3] = {D.daily ? D.hi[D.hi_i] : D.y[D.hi_i], D.daily ? D.lo[D.lo_i] : D.y[D.lo_i], D.avg};
    for (int k = 0; k < 3; k++) {
        fmt_v(vs[k], b, sizeof(b));
        lv_label_set_text(D.stat_v[k], b);
        lv_label_set_text(D.stat_u[k], metric_unit(D.m));
    }
    fmt_when(D.hi_i, b, sizeof(b));
    lv_label_set_text(D.stat_s[0], b);
    fmt_when(D.lo_i, b, sizeof(b));
    lv_label_set_text(D.stat_s[1], b);
    lv_label_set_text_fmt(D.stat_s[2], "last %s", RANGE_NAME[D.r]);
}

/* the rose key: the speed bands (base km/h bounds) in the shown wind unit, centred under it */
static void rose_legend(void)
{
    lv_label_set_text(D.rose_lg_unit, u_wind_unit());
    for (int i = 0; i < WIND_BANDS; i++) {
        const int a = (int)lroundf(u_wind(wind_band_from(i)));
        if (i + 1 < WIND_BANDS) lv_label_set_text_fmt(D.rose_lg_key[i], "%d\xE2\x80\x93%d", a, (int)lroundf(u_wind(wind_band_from(i + 1))));
        else lv_label_set_text_fmt(D.rose_lg_key[i], "%d+", a);
    }
    lv_obj_update_layout(D.rose_lg);
    lv_obj_set_pos(D.rose_lg, RCX - lv_obj_get_width(D.rose_lg) / 2, CH - 62 + (30 - lv_obj_get_height(D.rose_lg)) / 2);
}

static lv_obj_t *dot(lv_obj_t *p, int32_t sz, uint32_t rgb)
{
    lv_obj_t *o = ui_card(p, 0, 0, sz, sz, LV_OPA_COVER, sz / 2);
    lv_obj_set_style_bg_color(o, lv_color_hex(rgb), 0);
    return o;
}

static void span(lv_obj_t *sp, const char *t, bool bold)
{
    lv_span_t *s = lv_spangroup_add_span(sp);
    lv_span_set_text(s, t);
    lv_style_set_text_font(lv_span_get_style(s), ui_font(bold ? UI_W700 : UI_W500, 20));
    lv_style_set_text_color(lv_span_get_style(s), lv_color_white());
}

static void set_bottom(void)
{
    lv_obj_clean(D.bottom);
    const metric_def_t *d = DEF();
    char b[64], v[24];
    if (D.rose_on) {                                                 /* where the wind came from */
        lv_obj_t *sp = lv_spangroup_create(D.bottom);
        lv_obj_set_width(sp, PR - 28 + 40);
        const wind_rose_t *w = &D.rose;
        float fsum = 0;
        for (int k = 0; k < WIND_SECTORS; k++) fsum += w->freq[k];
        if (!w->ok) span(sp, "No direction data for this range yet.", false);
        else if (fsum <= 0) span(sp, "Calm the whole time.", false);
        else {
            const int k = D.sel >= 0 ? D.sel : w->prevailing;
            span(sp, D.sel >= 0 ? "From " : "Mostly from ", false);
            snprintf(b, sizeof(b), "the %s", SECT_NAME[k]);
            span(sp, b, true);
            if (w->freq[k] <= 0) {
                snprintf(b, sizeof(b), " \xC2\xB7 not once in the last %s", RANGE_NAME[D.r]);
                span(sp, b, false);
            } else {
                span(sp, " \xC2\xB7 ", false);
                int pc = (int)lroundf(w->freq[k] * 100);
                snprintf(b, sizeof(b), pc ? "%d%%" : "<1%%", pc);
                span(sp, b, true);
                span(sp, " of the time \xC2\xB7 avg ", false);
                snprintf(b, sizeof(b), "%.*f %s", u_wind_dec(), (double)u_wind(w->mean_kmh[k]), u_wind_unit());
                span(sp, b, true);
            }
        }
        lv_spangroup_refresh(sp);
        return;
    }
    if (d->kind == MK_OWN) {                                         /* a sentence */
        lv_obj_t *sp = lv_spangroup_create(D.bottom);
        lv_obj_set_width(sp, CW - 56);
        span(sp, "Highest ", false);
        fmt_v(D.daily ? D.hi[D.hi_i] : D.y[D.hi_i], v, sizeof(v));
        snprintf(b, sizeof(b), "%s%s%s", v, strcmp(unit_short(), "\xC2\xB0") ? " " : "", unit_short());
        span(sp, b, true);
        fmt_when(D.hi_i, v, sizeof(v));
        snprintf(b, sizeof(b), " at %s, lowest ", v);
        span(sp, b, false);
        fmt_v(D.daily ? D.lo[D.lo_i] : D.y[D.lo_i], v, sizeof(v));
        snprintf(b, sizeof(b), "%s%s%s", v, strcmp(unit_short(), "\xC2\xB0") ? " " : "", unit_short());
        span(sp, b, true);
        fmt_when(D.lo_i, v, sizeof(v));
        snprintf(b, sizeof(b), " at %s. ", v);
        span(sp, b, false);
        float dlt = D.avg - D.avg_prev;
        const int dec = metric_decimals(D.m);
        if (!isfinite(dlt) || fabsf(dlt) < 0.15f * (dec >= 2 ? 0.01f : dec ? 1 : 3)) {
            snprintf(b, sizeof(b), "About the same as the previous %s.", RANGE_NAME[D.r]);
            span(sp, b, false);
        } else {
            span(sp, "On average ", false);
            snprintf(b, sizeof(b), "%.*f%s%s", dec, (double)fabsf(dlt), strcmp(unit_short(), "\xC2\xB0") ? " " : "", unit_short());
            span(sp, b, true);
            snprintf(b, sizeof(b), " %s than the previous %s.", dlt > 0 ? "higher" : "lower", RANGE_NAME[D.r]);
            span(sp, b, false);
        }
        lv_spangroup_refresh(sp);
        return;
    }
    /* time in each level: the share of points per level (comfort: on the heat index) */
    uint8_t nl;
    const metric_level_t *L = d->kind == MK_LEVEL ? d->levels : comfort_levels(&nl);
    if (d->kind == MK_LEVEL) nl = d->n_levels;
    int cnt[12] = {0}, tot = 0;
    for (int i = 0; i < D.n; i++) {
        const metric_level_t *l = level_at(i);
        if (!l || !isfinite(D.y[i])) continue;
        cnt[l - L]++;
        tot++;
    }
    const bool comfort = d->kind == MK_COMFORT;
    /* PM1 / PM4 have no official categories and borrow PM2.5's: say so */
    const bool borrowed = !comfort && d->levels == metric_def(M_IN_PM25)->levels && D.m != M_IN_PM25 && D.m != M_OUT_PM25;
    lv_obj_t *k = ui_label(D.bottom, comfort ? "Comfort \xC2\xB7 heat index" : borrowed ? "Time in each level \xC2\xB7 PM2.5 scale" : "Time in each level",
                           UI_W500, 17, UI_WHITE, UI_OPA_T2);
    const int32_t kw = comfort ? 250 : borrowed ? 300 : 200;
    lv_obj_set_width(k, kw);
    if (!tot) return;
    /* caption, bar, legend: with many levels tighten the gaps, then drop the level names */
    const lv_font_t *fn = ui_font(UI_W500, 17), *fp = ui_font(UI_W700, 16);
    int32_t names = 0, pcts = 0, nk = 0;
    for (int i = 0; i < nl && i < 12; i++) {
        if ((float)cnt[i] / tot <= 0.005f) continue;
        snprintf(b, sizeof(b), "%d%%", (int)lroundf((float)cnt[i] / tot * 100));
        names += ui_text_w(L[i].name, fn) + 2 + 8;
        pcts += ui_text_w(b, fp) + 2;
        nk++;
    }
    const int32_t room = CW - 56 - kw - 2 * 16 - 10, bar_max = comfort ? 470 : borrowed ? 420 : 520, bar_min = 140;
    int32_t gap = 24;
    bool show_names = true;
    int32_t lw = names + pcts + nk * (10 + 8) + (nk - 1) * gap;
    if (lw + bar_min > room) {
        gap = 14;
        lw = names + pcts + nk * (10 + 8) + (nk - 1) * gap;
    }
    if (lw + bar_min > room) {
        gap = 18;
        show_names = false;
        lw = pcts + nk * (10 + 6) + (nk - 1) * gap;
    }
    lv_obj_t *bar = ui_row(D.bottom, 3, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(bar, LV_CLAMP(bar_min, room - lw, bar_max), 14);
    lv_obj_t *lg = ui_row(D.bottom, gap, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_margin_left(lg, 10, 0);
    for (int i = 0; i < nl && i < 12; i++) {
        float f = (float)cnt[i] / tot;
        if (f <= 0.005f) continue;
        lv_obj_t *s = ui_card(bar, 0, 0, 10, 14, LV_OPA_COVER, 7);
        lv_obj_set_style_bg_color(s, lv_color_hex(L[i].rgb), 0);
        lv_obj_set_flex_grow(s, (uint8_t)LV_MAX(1, lroundf(f * 100)));
        lv_obj_t *it = ui_row(lg, show_names ? 8 : 6, LV_FLEX_ALIGN_CENTER);
        dot(it, 10, L[i].rgb);
        if (show_names) ui_label(it, L[i].name, UI_W500, 17, UI_WHITE, UI_OPA_T2);
        snprintf(b, sizeof(b), "%d%%", (int)lroundf(f * 100));
        ui_label(it, b, UI_W700, 16, UI_WHITE, LV_OPA_COVER);
    }
}

static void set_legend(void)
{
    const metric_def_t *d = DEF();
    uint32_t c0 = d->hue, c1 = d->hue;
    if (d->kind == MK_LEVEL) { c0 = level_rgb_of_value(D.amin); c1 = level_rgb_of_value(D.daily ? D.hi[D.hi_i] : D.y[D.hi_i]); }
    else if (d->kind == MK_COMFORT) {
        bool first = true;
        for (int i = 0; i < D.n; i++) {
            if (!isfinite(D.y[i])) continue;
            if (first) { c0 = color_at(i); first = false; }
            c1 = color_at(i);
        }
    }
    lv_obj_set_style_bg_color(D.lg_sw, lv_color_hex(c0), 0);
    lv_obj_set_style_bg_grad_color(D.lg_sw, lv_color_hex(c1), 0);
    lv_label_set_text_fmt(D.lg_txt, D.r == RANGE_1H ? "Last %s" : "Last %s", RANGE_NAME[D.r]);
    lv_label_set_text_fmt(D.lg_prev, "Previous %s", RANGE_NAME[D.r]);
    for (int i = 0; i < RANGE_COUNT; i++) {
        bool on = i == (int)D.r;
        lv_obj_set_style_bg_opa(D.seg[i], on ? UI_OPA_PILL : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(D.seg_txt[i], lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(D.seg_txt[i], on ? LV_OPA_COVER : UI_OPA_T2, 0);
    }
}

#define SHOW_WAIT_MS 300                 /* the data lands in tens of ms; never wait longer than this */
static void show_root(void)
{
    if (!D.show_wait) return;
    D.show_wait = false;
    if (D.show_t) { lv_timer_delete(D.show_t); D.show_t = NULL; }
    if (!D.open) return;
    lv_obj_set_hidden(D.root, false);
    ui_detail_shown(true);
}

static void show_cb(lv_timer_t *t) { (void)t; D.show_t = NULL; show_root(); }   /* one-shot: deletes itself */

static void fill_in(void);
static void loaded(void)
{
    fill_in();
    show_root();
}

static void fill_in(void)
{
    D.ok = D.n > 1;
    if (!D.ok) {
        lv_obj_set_hidden(D.bubble, true);
        lv_obj_clean(D.bottom);
        ui_label(D.bottom, "No history for this range yet.", UI_W500, 20, UI_WHITE, UI_OPA_T2);
        plot_redraw();
        return;
    }
    /* high / low / average (30D: daily highs and lows) */
    float hi = -1e9f, lo = 1e9f, sum = 0, psum = 0;
    int cnt = 0, pc = 0;
    D.hi_i = D.lo_i = -1;
    for (int i = 0; i < D.n; i++) {
        float h = D.daily ? D.hi[i] : D.y[i], l = D.daily ? D.lo[i] : D.y[i];
        if (!isfinite(D.y[i])) continue;
        if (h > hi) { hi = h; D.hi_i = i; }
        if (l < lo) { lo = l; D.lo_i = i; }
        sum += D.y[i];
        cnt++;
    }
    for (int i = 0; i < D.np; i++)
        if (isfinite(D.py[i])) { psum += D.py[i]; pc++; hi = fmaxf(hi, D.py[i]); lo = fminf(lo, D.py[i]); }
    D.avg = cnt ? sum / cnt : NAN;
    D.avg_prev = pc ? psum / pc : NAN;
    axis(hi, lo);
    if (D.at_req >= 0 && D.at_req < D.n) D.cur = D.at_req;
    else if (!(D.keep_cur && D.cur >= 0 && D.cur < D.n && isfinite(D.y[D.cur]))) D.cur = D.hi_i;   /* starts on the high */
    D.at_req = -1;
    D.keep_cur = false;
    render_fill();
    set_stats();
    set_legend();
    set_bottom();
    place_bubble();
    plot_redraw();
}

/* ---------------------------------------------------------------- build */
static void on_back(lv_event_t *e) { (void)e; ui_detail_close(); }

/* refresh: same as a pull on Home; the button's icon turns while it runs */
static void ref_spin(void *o, int32_t v) { lv_image_set_rotation(o, v); }

static void ref_stop(void)
{
    if (D.ref_t) { lv_timer_delete(D.ref_t); D.ref_t = NULL; }
    lv_anim_delete(D.ref_icon, ref_spin);
    lv_image_set_rotation(D.ref_icon, 0);
}

static void ref_watch(lv_timer_t *t)
{
    (void)t;
    if (ui_refresh_state() != UI_REFRESH_BUSY) ref_stop();
}

static void on_refresh(lv_event_t *e)
{
    (void)e;
    if (D.ref_t) return;                                             /* one at a time */
    ui_refresh_now();
    if (ui_refresh_state() != UI_REFRESH_BUSY) return;               /* answered at once */
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, D.ref_icon);
    lv_anim_set_exec_cb(&a, ref_spin);
    lv_anim_set_values(&a, 0, 3600);
    lv_anim_set_duration(&a, 900);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
    D.ref_t = lv_timer_create(ref_watch, 100, NULL);
}

static void on_range(lv_event_t *e)
{
    range_t r = (range_t)(intptr_t)lv_event_get_user_data(e);
    if (r == D.r) return;
    D.r = r;
    D.sel = -1;
    D.rose_press_k = -2;
    load();
}

static int size_group(metric_id_t m)
{
    for (int g = 0; g < NGRP; g++)
        for (int i = 0; i < NSZ; i++)
            if (SZ[g].m[i] == m) return g;
    return -1;
}

static void size_buttons(int g, metric_id_t m);

/* the chart keeps the old size until the new one's data is in, then changes in one go (commit) */
static void on_size(lv_event_t *e)
{
    int g = size_group(D.m), i = (int)(intptr_t)lv_event_get_user_data(e);
    if (g < 0 || SZ[g].m[i] == (D.switching ? D.want : D.m)) return;
    D.want = SZ[g].m[i];
    D.switching = true;
    size_buttons(g, D.want);
    load();
}

static void stat_col(lv_obj_t *row, int k, const char *key)
{
    lv_obj_t *c = ui_col(row, 0, LV_FLEX_ALIGN_START);
    ui_label(c, key, UI_W500, 17, UI_WHITE, UI_OPA_T2);
    lv_obj_t *vr = ui_row(c, 3, LV_FLEX_ALIGN_END);
    lv_obj_set_style_margin_top(vr, 2, 0);
    D.stat_v[k] = ui_label(vr, "", UI_W500, 34, UI_WHITE, LV_OPA_COVER);
    D.stat_u[k] = ui_label(vr, "", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_translate_y(D.stat_u[k], -5, 0);
    D.stat_s[k] = ui_label(c, "", UI_W500, 16, UI_WHITE, UI_OPA_T3);
    if (k < 2) {
        lv_obj_t *dv = ui_card(row, 0, 0, 1, 76, 64, 0);
        lv_obj_set_style_bg_color(dv, lv_color_white(), 0);
    }
}

static void build(lv_obj_t *scr)
{
    D.root = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_clickable(D.root, true);                    /* nothing underneath takes a touch */
    lv_obj_set_scroll_chain(D.root, false);
    D.bg = lv_image_create(D.root);
    lv_obj_set_pos(D.bg, 0, 0);
    ui_cover(D.bg);                                        /* nothing under the history screen is drawn */

    /* top bar: back pill + title */
    lv_obj_t *tb = ui_row(D.root, 20, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(tb, 32, 24);
    lv_obj_t *pill = ui_row(tb, 6, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(pill, 52);
    lv_obj_set_style_pad_left(pill, 12, 0);
    lv_obj_set_style_pad_right(pill, 22, 0);
    lv_obj_set_style_radius(pill, 26, 0);
    lv_obj_set_style_bg_color(pill, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(pill, UI_OPA_PILL, 0);
    lv_obj_t *chev = ui_icon(pill, &img_li_chev_22, NAVY_TXT, LV_OPA_COVER);
    lv_image_set_rotation(chev, 1800);
    D.back_txt = ui_label(pill, "", UI_W700, 24, NAVY_TXT, LV_OPA_COVER);
    ui_tap(pill, on_back, NULL);
    D.title = ui_label(tb, "", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    D.sz = ui_row(tb, 2, LV_FLEX_ALIGN_CENTER);                /* particle size switch */
    lv_obj_set_style_pad_all(D.sz, 4, 0);
    lv_obj_set_style_radius(D.sz, 24, 0);
    lv_obj_set_style_bg_color(D.sz, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(D.sz, 26, 0);
    for (int i = 0; i < NSZ; i++) {
        D.sz_btn[i] = ui_row(D.sz, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(D.sz_btn[i], 16, 0);
        lv_obj_set_style_pad_ver(D.sz_btn[i], 8, 0);
        lv_obj_set_style_radius(D.sz_btn[i], 20, 0);
        lv_obj_set_style_bg_color(D.sz_btn[i], lv_color_white(), 0);
        D.sz_txt[i] = ui_label(D.sz_btn[i], "", UI_W600, 18, UI_WHITE, UI_OPA_T2);
        lv_obj_set_clickable(D.sz_btn[i], true);
        lv_obj_add_event_cb(D.sz_btn[i], on_size, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }

    /* header card */
    lv_obj_t *hc = ui_card(D.root, 32, 96, CW, 128, OPA_CARD, UI_RADIUS);
    lv_obj_t *hl = ui_col(hc, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(hl, 28, 18);
    lv_obj_t *lr = ui_row(hl, 8, LV_FLEX_ALIGN_CENTER);
    D.hd_icon = ui_icon(lr, &img_li_co2_20, UI_WHITE, LV_OPA_COVER);
    D.hd_label = ui_label(lr, "", UI_W500, 18, UI_WHITE, LV_OPA_COVER);
    lv_obj_t *vr = ui_row(hl, 0, LV_FLEX_ALIGN_END);
    D.val = ui_label(vr, "", UI_W300, 64, UI_WHITE, LV_OPA_COVER);
    D.unit = ui_label(vr, "", UI_W500, 24, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_margin_left(D.unit, 8, 0);
    lv_obj_set_style_translate_y(D.unit, -12, 0);
    lv_obj_t *st = ui_row(vr, 8, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_margin_left(st, 18, 0);
    lv_obj_set_style_translate_y(st, -12, 0);
    D.st_dot = dot(st, 12, UI_GOOD);
    D.st_txt = ui_label(st, "", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    D.st_adv = ui_label(st, "", UI_W500, 22, UI_WHITE, UI_OPA_T2);
    lv_obj_t *sr = ui_row(hc, 36, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(sr, LV_ALIGN_TOP_RIGHT, -36, 22);
    stat_col(sr, 0, "High");
    stat_col(sr, 1, "Low");
    stat_col(sr, 2, "Average");

    /* chart card */
    D.chart = ui_card(D.root, 32, 240, CW, CH, OPA_CARD, UI_RADIUS);
    lv_obj_set_clickable(D.chart, true);
    D.plot = ui_box(D.chart, 0, 0, CW, CH);                  /* first child: under legend, bubble, rows */
    lv_obj_add_event_cb(D.plot, plot_draw, LV_EVENT_DRAW_MAIN, NULL);   /* not clickable: touches reach the card */
    lv_obj_add_event_cb(D.chart, on_chart_touch, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(D.chart, on_chart_touch, LV_EVENT_PRESSING, NULL);

    lv_obj_t *lg = ui_row(D.chart, 30, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(lg, 28, 30);
    lv_obj_t *l1 = ui_row(lg, 10, LV_FLEX_ALIGN_CENTER);
    D.lg_sw = ui_card(l1, 0, 0, 34, 3, LV_OPA_COVER, 2);
    lv_obj_set_style_bg_grad_dir(D.lg_sw, LV_GRAD_DIR_HOR, 0);
    D.lg_txt = ui_label(l1, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
    lv_obj_t *l2 = ui_row(lg, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *dash = ui_box(l2, 0, 0, 34, 2);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *dd = ui_card(dash, i * 12, 0, 6, 2, 153, 1);
        lv_obj_set_style_bg_color(dd, lv_color_white(), 0);
    }
    D.lg_prev = ui_label(l2, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);

    lv_obj_t *seg = ui_row(D.chart, 4, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(seg, LV_ALIGN_TOP_RIGHT, -24, 18);
    lv_obj_set_style_pad_all(seg, 5, 0);
    lv_obj_set_style_radius(seg, 26, 0);
    lv_obj_set_style_bg_color(seg, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(seg, 26, 0);
    for (int i = 0; i < RANGE_COUNT; i++) {
        D.seg[i] = ui_row(seg, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(D.seg[i], 20, 0);
        lv_obj_set_style_pad_ver(D.seg[i], 9, 0);
        lv_obj_set_style_radius(D.seg[i], 21, 0);
        lv_obj_set_style_bg_color(D.seg[i], lv_color_white(), 0);
        D.seg_txt[i] = ui_label(D.seg[i], RANGE_KEY[i], UI_W600, 19, UI_WHITE, UI_OPA_T2);
        lv_obj_set_clickable(D.seg[i], true);
        lv_obj_add_event_cb(D.seg[i], on_range, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }

    /* refresh, left of the range control and as tall */
    D.ref = ui_row(D.chart, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(D.ref, 52, 52);
    lv_obj_set_style_radius(D.ref, 26, 0);
    lv_obj_set_style_bg_color(D.ref, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(D.ref, 26, 0);
    lv_obj_set_style_bg_opa(D.ref, 64, LV_STATE_PRESSED);
    lv_obj_set_flex_align(D.ref, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    D.ref_icon = ui_icon(D.ref, &img_li_refresh_22, UI_WHITE, LV_OPA_COVER);
    lv_image_set_pivot(D.ref_icon, 11, 11);
    lv_obj_update_layout(seg);
    lv_obj_align_to(D.ref, seg, LV_ALIGN_OUT_LEFT_MID, -12, 0);
    lv_obj_set_ext_click_area(D.ref, 8);
    ui_tap(D.ref, on_refresh, NULL);

    /* readout bubble */
    D.bubble = ui_col(D.chart, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_width(D.bubble, 236);
    lv_obj_set_style_pad_hor(D.bubble, 16, 0);
    lv_obj_set_style_pad_ver(D.bubble, 10, 0);
    lv_obj_set_style_radius(D.bubble, 18, 0);
    lv_obj_set_style_bg_color(D.bubble, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(D.bubble, LV_OPA_COVER, 0);   /* opaque: nothing under it is blended */
    D.b_when = ui_label(D.bubble, "", UI_W600, 15, NAVY_TXT, 179);
    lv_obj_t *bv = ui_row(D.bubble, 4, LV_FLEX_ALIGN_END);
    D.b_val = ui_label(bv, "", UI_W600, 26, NAVY_TXT, LV_OPA_COVER);
    D.b_unit = ui_label(bv, "", UI_W600, 16, NAVY_TXT, 179);
    lv_obj_set_style_translate_y(D.b_unit, -4, 0);
    D.b_sub = ui_label(D.bubble, "", UI_W600, 15, NAVY_TXT, 179);
    D.b_chip = ui_row(D.bubble, 7, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_margin_top(D.b_chip, 2, 0);
    D.b_dot = dot(D.b_chip, 10, UI_GOOD);
    D.b_chip_txt = ui_label(D.b_chip, "", UI_W600, 15, NAVY_TXT, LV_OPA_COVER);

    /* rose key: the speed bands, centred under the rose */
    D.rose_lg = ui_row(D.chart, 16, LV_FLEX_ALIGN_CENTER);
    D.rose_lg_unit = ui_label(D.rose_lg, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
    for (int i = 0; i < WIND_BANDS; i++) {
        lv_obj_t *it = ui_row(D.rose_lg, 7, LV_FLEX_ALIGN_CENTER);
        lv_obj_t *sw = ui_card(it, 0, 0, 14, 14, LV_OPA_COVER, 4);
        lv_obj_set_style_bg_color(sw, lv_color_hex(BAND_RGB[i]), 0);
        D.rose_lg_key[i] = ui_label(it, "", UI_W600, 17, UI_WHITE, LV_OPA_COVER);
    }
    rose_legend();
    lv_obj_set_hidden(D.rose_lg, true);

    /* summary row */
    D.bottom = ui_row(D.chart, 16, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(D.bottom, 28, CH - 62);
    lv_obj_set_height(D.bottom, 30);

    lv_obj_set_hidden(D.root, true);
}

/* ---------------------------------------------------------------- api */
static const lv_image_dsc_t *icon_of(metric_id_t m)
{
    switch (m) {
    case M_IN_CO2: return &img_li_co2_20;
    case M_IN_PM25: case M_IN_PM10: case M_IN_PM1: case M_IN_PM4: case M_OUT_PM25: case M_OUT_PM10: case M_OUT_PM1: return &img_li_sparkle_20;
    case M_IN_AQI: case M_OUT_AQI: return &img_li_mask_20;
    case M_IN_TEMP: case M_OUT_TEMP: case M_IN_HEAT: case M_OUT_HEAT: return &img_li_thermo_20;
    case M_IN_HUM: case M_OUT_HUM: case M_OUT_DEW: return &img_li_drop_20;
    case M_OUT_PRESS: return &img_li_gauge_20;
    case M_OUT_WIND: case M_OUT_GUST: case M_OUT_WDIR: return &img_li_wind_20;
    case M_OUT_RAIN: return &img_li_rain_20;
    default: return &img_li_sunrise_20;
    }
}

void ui_detail_create(lv_obj_t *scr)
{
    memset(&D, 0, sizeof(D));
    D.r = RANGE_24H;
    D.pr = PR_FULL;
    D.sel = -1;
    D.rose_press_k = -2;
    D.at_req = -1;
    build(scr);
}

/* everything that follows the metric; the data comes with load() */
static void set_metric(metric_id_t m)
{
    D.m = m;
    /* nothing of the previous metric stays up while the new one's history is on its way */
    D.ok = false;
    D.n = D.np = 0;
    lv_obj_set_hidden(D.bubble, true);
    lv_obj_clean(D.bottom);
    for (int k = 0; k < 3; k++) {
        lv_label_set_text(D.stat_v[k], "--");
        lv_label_set_text(D.stat_u[k], metric_unit(m));
        lv_label_set_text(D.stat_s[k], "");
    }
    plot_redraw();
    D.rose_on = m == M_OUT_WIND;
    D.pr = D.rose_on ? PR_WIND : PR_FULL;
    D.sel = -1;
    D.rose_press_k = -2;
    if (D.rose_on) rose_legend();                              /* units may have changed */
    lv_obj_set_hidden(D.rose_lg, !D.rose_on);
    const metric_def_t *d = DEF();
    const int g = size_group(m);
    if (g >= 0) lv_label_set_text_fmt(D.title, "%s \xC2\xB7 history", SZ[g].title);
    else lv_label_set_text_fmt(D.title, "%s \xC2\xB7 history", d->title);
    lv_obj_set_hidden(D.sz, g < 0);
    size_buttons(g, m);
    lv_image_set_src(D.hd_icon, icon_of(m));
    lv_obj_set_style_image_recolor(D.hd_icon, lv_color_hex(d->hue), 0);
    lv_obj_set_style_text_color(D.hd_label, lv_color_hex(d->hue), 0);
    set_header();
}

static void size_buttons(int g, metric_id_t m)
{
    for (int i = 0; g >= 0 && i < NSZ; i++) {
        metric_id_t k = SZ[g].m[i];
        bool has = k < M_COUNT && D.s->q[k] != Q_NONE, on = k == m;  /* a size the sensor never reported: no button */
        lv_obj_set_hidden(D.sz_btn[i], !has);
        if (!has) continue;
        lv_label_set_text(D.sz_txt[i], SZ[g].key[i]);
        lv_obj_set_style_bg_opa(D.sz_btn[i], on ? UI_OPA_PILL : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(D.sz_txt[i], lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(D.sz_txt[i], on ? LV_OPA_COVER : UI_OPA_T2, 0);
    }
}

bool ui_detail_open(metric_id_t m, ui_page_t back)
{
    if (!D.s || m >= M_COUNT || D.s->q[m] == Q_NONE) return false;   /* never reported: no history */
    if (!D.bg_buf) {                                                  /* the data screens' own static sky */
        D.bg_buf = ui_data_bg();
        if (D.bg_buf) lv_image_set_src(D.bg, D.bg_buf);
        ui_glass_root(D.root, &D.bg_buf);                             /* its cards: tinted glass */
    }
    D.back = back;
    lv_label_set_text(D.back_txt, PAGE_NAME[back]);
    D.switching = false;                                              /* a size switch still loading: dropped */
    set_metric(m);
    D.open = true;
    /* no fade-in (whole-screen opacity is slow); shown once the data is in */
    if (lv_obj_is_hidden(D.root) && !D.show_wait) {
        D.show_wait = true;
        D.show_t = lv_timer_create(show_cb, SHOW_WAIT_MS, NULL);
        lv_timer_set_repeat_count(D.show_t, 1);
    }
    load();
    return true;
}

void ui_detail_close(void)
{
    if (!D.open) return;
    D.open = false;
    ref_stop();                                                      /* the icon stops turning; the refresh goes on */
    show_root();                                                     /* a pending show: dropped (not open) */
    D.gen++;                                                         /* answers still on their way are dropped */
    lv_obj_set_hidden(D.root, true);
    ui_detail_shown(false);
}

bool ui_detail_is_open(void) { return D.open; }
lv_obj_t *ui_detail_root(void) { return D.root; }

void ui_detail_update(const ui_state_t *s)
{
    D.s = s;
    if (!D.open) return;
    set_header();
    D.keep_cur = true;
    load();                                                          /* the live point moved on */
}

int ui_detail_bench_cursor(int k)
{
    if (!D.open || !D.ok || D.n < 2) return 0;
    set_cursor((k % 40) * (D.n - 1) / 39);
    return D.n;
}

/* debug: UI_DETAIL=co2|pm1|pm25|pm4|pm10|aqi|temp|itemp|hum|ohum|press|wind|rain|lux|dew|opm1|opm25|opm10|oaqi, UI_RANGE=0..4, UI_AT=index */
void ui_detail_debug(void)
{
    static const struct { const char *k; metric_id_t m; ui_page_t back; } K[] = {
        {"co2", M_IN_CO2, PAGE_BEDROOM}, {"pm25", M_IN_PM25, PAGE_BEDROOM}, {"pm10", M_IN_PM10, PAGE_BEDROOM},
        {"pm1", M_IN_PM1, PAGE_BEDROOM}, {"pm4", M_IN_PM4, PAGE_BEDROOM},
        {"aqi", M_IN_AQI, PAGE_BEDROOM}, {"itemp", M_IN_TEMP, PAGE_BEDROOM}, {"hum", M_IN_HUM, PAGE_BEDROOM},
        {"temp", M_OUT_TEMP, PAGE_OUTSIDE}, {"ohum", M_OUT_HUM, PAGE_OUTSIDE}, {"press", M_OUT_PRESS, PAGE_OUTSIDE},
        {"wind", M_OUT_WIND, PAGE_OUTSIDE}, {"rain", M_OUT_RAIN, PAGE_OUTSIDE}, {"lux", M_OUT_LUX, PAGE_OUTSIDE},
        {"dew", M_OUT_DEW, PAGE_OUTSIDE}, {"opm1", M_OUT_PM1, PAGE_OUTSIDE}, {"opm25", M_OUT_PM25, PAGE_OUTSIDE},
        {"opm10", M_OUT_PM10, PAGE_OUTSIDE}, {"oaqi", M_OUT_AQI, PAGE_OUTSIDE},
    };
    const char *k = ui_env("UI_DETAIL"), *r = ui_env("UI_RANGE"), *a = ui_env("UI_AT");
    if (!k) return;
    if (r && atoi(r) >= 0 && atoi(r) < RANGE_COUNT) D.r = (range_t)atoi(r);
    if (a) D.at_req = atoi(a);
    for (size_t i = 0; i < sizeof(K) / sizeof(K[0]); i++)
        if (!strcmp(k, K[i].k)) ui_detail_open(K[i].m, K[i].back);
}
