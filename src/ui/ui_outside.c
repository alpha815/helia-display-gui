/*
 * ui_outside.c  -  Outside page
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_comp.h"
#include "ui_detail.h"
#include "metric_defs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define X(i) (32 + (i) * 308)
#define ROW(r) ((r) ? 440 : 96)
#define IW 244
#define NBARS 9
#define NPM 3
#define PM_Y 166            /* first particle row, level with the neighbours' bars */
#define PM_DY 34

static const metric_id_t PM_IDS[NPM] = {M_OUT_PM1, M_OUT_PM25, M_OUT_PM10};

static struct {
    lv_obj_t *tile[8];
    lv_obj_t *v_temp, *temp_bar, *temp_lo, *temp_hi, *temp_cap, *temp_val, *temp_unit;
    lv_obj_t *v_hum, *hum_bar, *hum_cap, *hum_val, *hum_unit;
    lv_obj_t *v_wind, *compass, *wind_val, *wind_cap, *gust;
    lv_obj_t *v_press, *gauge, *press_val, *press_cap;
    lv_obj_t *v_rain, *bars[NBARS], *rain_val, *rain_unit;
    lv_obj_t *v_sun, *sun_bar, *sun_cap, *sun_val, *sun_unit;
    lv_obj_t *v_air, *air_bar, *air_cap, *air_val, *air_unit;
    lv_obj_t *v_pm, *pm_bar[NPM], *pm_val[NPM], *pm_cap;
} O;

static uint32_t lighten(uint32_t rgb, float k)
{
    uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
    r += (uint32_t)((255 - r) * k); g += (uint32_t)((255 - g) * k); b += (uint32_t)((255 - b) * k);
    return (r << 16) | (g << 8) | b;
}

/* ---------------------------------------------------------------- build */
static void on_tile(lv_event_t *e) { ui_detail_open((metric_id_t)(intptr_t)lv_event_get_user_data(e), PAGE_OUTSIDE); }

void ui_outside_create(lv_obj_t *t)
{
    ui_topbar(t, &img_li_station_24, "Outside", true);
    lv_obj_t *c, *l[2];

    c = ui_tile(t, X(0), ROW(0), &img_li_thermo_20, "Temperature", &O.v_temp);
    O.tile[0] = c;
    O.temp_bar = ui_softbar(c, 24, 150, IW);
    static const char *const LH[2] = {"Low", "High"};
    ui_caps_row(c, 24, 172, IW, LH, 2, l);
    O.temp_lo = l[0]; O.temp_hi = l[1];
    O.temp_cap = ui_cap(c, "", 96);
    ui_bigval(c, &O.temp_val, &O.temp_unit);

    c = ui_tile(t, X(1), ROW(0), &img_li_drop_20, "Humidity", &O.v_hum);
    O.tile[1] = c;
    O.hum_bar = ui_softbar(c, 24, 160, IW);
    O.hum_cap = ui_cap(c, "", 96);
    ui_bigval(c, &O.hum_val, &O.hum_unit);

    c = ui_tile(t, X(2), ROW(0), &img_li_wind_20, "Wind", &O.v_wind);
    O.tile[2] = c;
    O.compass = ui_compass(c, (292 - 170) / 2, 118, 170);
    ui_center_value(c, 118, 170, 40, &O.wind_val, &O.wind_cap);
    O.gust = ui_label(c, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_align(O.gust, LV_ALIGN_BOTTOM_MID, 0, -16);

    c = ui_tile(t, X(3), ROW(0), &img_li_gauge_20, "Pressure", &O.v_press);
    O.tile[3] = c;
    O.gauge = ui_gauge(c, (292 - 190) / 2, 112, 190, 12, true, true);
    ui_center_value(c, 112, 190, 40, &O.press_val, &O.press_cap);

    c = ui_tile(t, X(0), ROW(1), &img_li_rain_20, "Rain", &O.v_rain);
    O.tile[4] = c;
    lv_obj_t *bb = ui_box(c, 24, 136, NBARS * 27, 56);
    for (int i = 0; i < NBARS; i++) O.bars[i] = ui_card(bb, i * 27, 52, 19, 4, 89, 5);
    lv_obj_t *rc = ui_label(c, "Chance over the next 24 h", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(rc, 24, 136 + 56 + 8);
    ui_bigval(c, &O.rain_val, &O.rain_unit);

    c = ui_tile(t, X(1), ROW(1), &img_li_sparkle_20, "Sunlight", &O.v_sun);
    O.tile[5] = c;
    O.sun_bar = ui_scalebar(c, 24, 150, IW, UI_RAMP_SUN, 5);
    O.sun_cap = ui_label(c, "UV index", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(O.sun_cap, 24, 150 + 26 + 10);
    ui_bigval(c, &O.sun_val, &O.sun_unit);

    c = ui_tile(t, X(2), ROW(1), &img_li_mask_20, "Outdoor air", &O.v_air);
    O.tile[6] = c;
    O.air_bar = ui_scalebar(c, 24, 150, IW, UI_RAMP_AIR, 6);
    static const char *const GH[2] = {"Good", "Hazardous"};
    ui_caps_row(c, 24, 150 + 26 + 10, IW, GH, 2, NULL);
    O.air_cap = ui_cap(c, "", 96);
    ui_bigval(c, &O.air_val, &O.air_unit);

    /* particles: the Bedroom tile's rows (ui_bedroom.c), three sizes */
    c = ui_tile(t, X(3), ROW(1), &img_li_sparkle_20, "Particles", &O.v_pm);
    O.tile[7] = c;
    static const char *const PMN[NPM] = {"PM1", "PM2.5", "PM10"};
    for (int i = 0; i < NPM; i++) {
        int32_t y = PM_Y + i * PM_DY;
        lv_obj_t *k = ui_label(c, PMN[i], UI_W500, 16, UI_WHITE, UI_OPA_T2);
        lv_obj_set_pos(k, 24, y);
        O.pm_bar[i] = ui_levelbar(c, IW - 80 - 54, 10);   /* label 80 | bar | 10 gap + value 44 */
        lv_obj_set_pos(O.pm_bar[i], 24 + 80, y + 5);
        O.pm_val[i] = ui_label(c, "", UI_W600, 18, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_width(O.pm_val[i], 44);
        lv_obj_set_style_text_align(O.pm_val[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(O.pm_val[i], 24 + IW - 44, y - 2);
    }
    O.pm_cap = ui_label(c, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(O.pm_cap, 24, PM_Y + NPM * PM_DY + 4);

    /* each tile opens its history (a sensor that never reported has none: the tap does nothing) */
    static const metric_id_t TM[8] = {M_OUT_TEMP, M_OUT_HUM, M_OUT_WIND, M_OUT_PRESS, M_OUT_RAIN, M_OUT_LUX, M_OUT_AQI, M_OUT_PM25};
    for (int i = 0; i < 8; i++) ui_tap(O.tile[i], on_tile, (void *)(intptr_t)TM[i]);
    /* each size row opens its own history (the rest of the tile opens PM2.5) */
    for (int i = 0; i < NPM; i++) {
        lv_obj_t *hit = ui_box(c, 12, PM_Y + i * PM_DY - 8, 292 - 24, PM_DY);
        lv_obj_set_style_bg_color(hit, lv_color_white(), 0);
        lv_obj_set_style_radius(hit, 10, 0);
        ui_tap(hit, on_tile, (void *)(intptr_t)PM_IDS[i]);
    }
}

/* ---------------------------------------------------------------- verdicts */
static const char *dir_long(float deg)
{
    static const char *const n[] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    deg = fmodf(deg, 360);
    if (deg < 0) deg += 360;
    return n[(int)((deg + 22.5f) / 45) % 8];
}

/* the first likely rain in the next 48 h: "Rain likely early Monday" */
#define uv_band(u) ui_wx_uv_band((float)(u))

/* the highest hourly UV from now to the end of day k (0 = today), and when; -1 = none known */
static float uv_peak(const ui_state_t *s, int k, time_t *at)
{
    const wx_snapshot_t *w = &s->wx;
    const time_t d0 = k ? ui_day_start(s->now, k) : 0, d1 = ui_day_start(s->now, k + 1);
    float best = -1;
    for (int i = 0; i < w->n; i++) {
        const wx_slot_t *sl = &w->slot[i];
        if (sl->dt < d0 || sl->dt >= d1 || !isfinite(sl->uv)) continue;
        if (sl->uv > best) { best = sl->uv; *at = sl->dt; }
    }
    return best;
}

static void next_rain(const ui_state_t *s, char *buf, size_t n)
{
    char sum[160];
    ui_wx_summary(&s->wx, s->days, 0, s->now, sum, sizeof(sum));    /* n_days 0: only the rain sentence */
    const char *p = strstr(sum, " likely ");
    if (p && strncmp(sum, "Dry", 3)) {
        snprintf(buf, n, "Rain%s", p);
        size_t l = strlen(buf);
        if (l && buf[l - 1] == '.') buf[l - 1] = 0;
    } else snprintf(buf, n, "No rain in the next two days");
}

/* "Low 9°" / "Low --" while there is no reading */
static void deg_text(lv_obj_t *l, const char *pre, float c)
{
    if (isfinite(c)) lv_label_set_text_fmt(l, "%s%d\xC2\xB0", pre, (int)lroundf(u_temp(c)));
    else lv_label_set_text_fmt(l, "%s--", pre);
}

void ui_outside_update(const ui_state_t *s)
{
    const live_snapshot_t *lv = &s->live;
    const wx_snapshot_t *w = &s->wx;
    char b[96], r[64];

    /* temperature */
    float T = lv->v[M_OUT_TEMP], d24 = T - s->st[M_OUT_TEMP].ago_24h;
    if (!isfinite(d24) || fabsf(d24) < 0.5f) snprintf(b, sizeof(b), "About the same as yesterday");
    else snprintf(b, sizeof(b), "%d\xC2\xB0 %s than yesterday", (int)lroundf(u_tdelta(fabsf(d24))), d24 > 0 ? "warmer" : "colder");
    lv_label_set_text(O.v_temp, b);
    ui_softbar_set(O.temp_bar, (T - 5) / 20, true, -1, -1);
    deg_text(O.temp_lo, "Low ", s->st[M_OUT_TEMP].ok ? s->st[M_OUT_TEMP].today_min : NAN);
    if (s->n_days) lv_label_set_text_fmt(O.temp_hi, "High %d\xC2\xB0", s->days[0].hi);
    else deg_text(O.temp_hi, "High ", s->st[M_OUT_TEMP].ok ? s->st[M_OUT_TEMP].today_max : NAN);
    deg_text(O.temp_cap, "Feels like ", s->q[M_OUT_HEAT] != Q_NONE ? lv->v[M_OUT_HEAT] : NAN);   /* last value when offline */
    metric_fmt(M_OUT_TEMP, T, b, sizeof(b));
    lv_label_set_text(O.temp_val, b);
    lv_label_set_text(O.temp_unit, u_temp_unit());

    /* humidity */
    float RH = lv->v[M_OUT_HUM], dh = RH - s->st[M_OUT_HUM].ago_24h;
    lv_label_set_text(O.v_hum, !isfinite(dh) || fabsf(dh) < 5 ? "Similar to yesterday" : dh > 0 ? "More humid than yesterday" : "Drier than yesterday");
    ui_softbar_set(O.hum_bar, RH / 100, false, -1, -1);
    deg_text(O.hum_cap, "Dew point ", s->q[M_OUT_DEW] != Q_NONE ? lv->v[M_OUT_DEW] : NAN);
    lv_label_set_text_fmt(O.hum_val, "%d", (int)lroundf(RH));
    lv_label_set_text(O.hum_unit, "%");

    /* wind */
    float wind = fmaxf(0, lv->v[M_OUT_WIND]);
    if (wind < 1) snprintf(b, sizeof(b), "Calm");
    else snprintf(b, sizeof(b), "%s from the %s", beaufort_name(wind), dir_long(lv->v[M_OUT_WDIR]));
    lv_label_set_text(O.v_wind, b);
    ui_compass_set(O.compass, lv->v[M_OUT_WDIR]);
    metric_fmt(M_OUT_WIND, wind, b, sizeof(b));
    lv_label_set_text(O.wind_val, b);
    lv_label_set_text(O.wind_cap, u_wind_unit());
    ui_compass_set_rose(O.compass, s->rose.ok ? &s->rose.band[0][0] : NULL);
    metric_fmt(M_OUT_GUST, lv->v[M_OUT_GUST], r, sizeof(r));
    if (s->rose.ok) lv_label_set_text_fmt(O.gust, "Gusts %s %s \xC2\xB7 24 h rose", r, u_wind_unit());
    else lv_label_set_text_fmt(O.gust, "Gusts up to %s %s", r, u_wind_unit());

    /* pressure: trend over 3 h + level */
    float P = lv->v[M_OUT_PRESS], dp = P - s->st[M_OUT_PRESS].ago_3h;
    const char *trend = dp > 1 ? "Currently rising" : dp < -1 ? "Currently falling" : "Steady";
    const char *what = dp > 1 ? (P >= 1010 ? "settled weather" : "improving")
                     : dp < -1 ? (P < 1005 ? "unsettled weather" : "change coming")
                     : (P >= 1015 ? "settled weather" : "changeable");
    snprintf(b, sizeof(b), "%s, %s", trend, what);
    lv_label_set_text(O.v_press, b);
    ui_gauge_set(O.gauge, (P - 970) / 80, 0xFFFFFF);
    metric_fmt(M_OUT_PRESS, P, b, sizeof(b));
    lv_label_set_text(O.press_val, b);
    if (isfinite(dp)) lv_label_set_text_fmt(O.press_cap, "%s \xC2\xB7 %+.*f in 3 h", u_press_unit(), u_press_dec() > 0 ? u_press_dec() : 1, (double)u_press(dp));
    else lv_label_set_text(O.press_cap, u_press_unit());

    /* rain: the station's gauge once it has one; until then OWM (now + the next 24 h) */
    const bool gauge = s->q[M_OUT_RAIN] != Q_NONE;
    next_rain(s, r, sizeof(r));
    float rain_mm = 0;
    if (gauge) {
        rain_mm = s->st[M_OUT_RAIN].ok && isfinite(s->st[M_OUT_RAIN].today_sum) ? s->st[M_OUT_RAIN].today_sum : 0;
        if (lv->ok[M_OUT_RAIN] && lv->v[M_OUT_RAIN] > 0) snprintf(b, sizeof(b), "Raining now. %s", r);
        else if (rain_mm > 0.05f) snprintf(b, sizeof(b), "Wet today. %s", r);
        else snprintf(b, sizeof(b), "Dry today. %s", r);
    } else {
        const uint16_t c = w->now.cond_id;
        const bool wet_now = (c >= 200 && c < 600) || w->now.rain_mm > 0;
        for (int i = 0; i < w->n; i++)
            if (w->slot[i].dt < s->now + 24 * 3600) rain_mm += w->slot[i].rain_mm;
        snprintf(b, sizeof(b), "%s. %s", wet_now ? "Raining now" : "Dry now", r);
    }
    lv_label_set_text(O.v_rain, b);
    /* a bar per 3-hour column of the 24 h chart: the highest hourly chance in it */
    chart24_slot_t cs[CHART24_MAX];
    int n = ui_slots(s, SLOTS_RAIN, false, 0, cs, CHART24_MAX), pop[NBARS];
    for (int i = 0; i < NBARS; i++) pop[i] = -1;
    for (int k = 0; k < n; k++) {
        int c = (int)cs[k].x;
        if (c >= 0 && c < NBARS && cs[k].pop > pop[c]) pop[c] = cs[k].pop;
    }
    for (int i = 0; i < NBARS; i++) {
        int h = pop[i] >= 0 ? (int)fmaxf(4, pop[i] * 1.3f) : 4;
        if (h > 56) h = 56;
        lv_obj_set_y(O.bars[i], 56 - h);
        lv_obj_set_height(O.bars[i], h);
        bool wet = pop[i] >= 30;
        lv_obj_set_style_bg_color(O.bars[i], lv_color_hex(wet ? UI_RAIN : UI_WHITE), 0);
        lv_obj_set_style_bg_opa(O.bars[i], wet ? LV_OPA_COVER : 89, 0);
    }
    if (gauge || w->ok) lv_label_set_text_fmt(O.rain_val, "%.*f", u_rain_dec(), (double)u_rain(rain_mm));
    else lv_label_set_text(O.rain_val, "--");                        /* no forecast yet */
    lv_label_set_text_fmt(O.rain_unit, "%s %s", u_rain_unit(), gauge ? "today" : "next 24 h");

    /* sunlight: forecast UV on the bar, lux as the value (no UV from the provider: estimated from lux) */
    float lux = fmaxf(0, lv->v[M_OUT_LUX]), idx;
    const bool uv_ok = w->ok && isfinite(w->now.uv);
    if (uv_ok) {
        static const char *const SAY[5] = {"Low UV, no protection needed", "Moderate UV. Cover up at midday",
                                           "High UV. Shade and sunscreen", "Very high UV. Avoid the midday sun",
                                           "Extreme UV. Stay in the shade"};
        idx = fmaxf(0, w->now.uv);
        time_t at = 0;
        struct tm tm;
        if (idx < 0.5f && !ui_wx_is_day(w, s->now)) {
            /* night: the coming day's peak (before dawn, today's) */
            float pk = uv_peak(s, 0, &at);
            const char *when = "today";
            if (pk < 0.5f) { pk = uv_peak(s, 1, &at); when = "tomorrow"; }
            lv_label_set_text(O.v_sun, "Dark now");
            if (pk >= 0) snprintf(b, sizeof(b), "UV index \xC2\xB7 peak %d %s", (int)lroundf(pk), when);
            else snprintf(b, sizeof(b), "UV index");
        } else {
            const float pk = uv_peak(s, 0, &at);
            lv_label_set_text(O.v_sun, SAY[uv_band((int)lroundf(idx))]);
            if (pk >= idx + 0.5f) {
                ui_local(at, &tm);
                ui_fmt_hour(tm.tm_hour, r, sizeof(r));
                snprintf(b, sizeof(b), "UV index \xC2\xB7 peak %d at %s", (int)lroundf(pk), r);
            } else snprintf(b, sizeof(b), "UV index \xC2\xB7 easing off now");
        }
        lv_label_set_text(O.sun_cap, b);
    } else {
        idx = lux / 14000;
        const char *bright = lux >= 30000 ? "Bright sunshine" : lux >= 10000 ? "Bright daylight" : lux >= 1000 ? "Overcast light"
                           : lux > 0 ? "Dim light" : "Dark now";
        static const char *const STR[5] = {"low", "moderate", "high", "very high", "extreme"};
        if (idx >= 1) snprintf(b, sizeof(b), "%s, %s strength", bright, STR[uv_band((int)lroundf(idx))]);
        else snprintf(b, sizeof(b), "%s", bright);
        lv_label_set_text(O.v_sun, b);
        lv_label_set_text(O.sun_cap, "Estimated from light sensor");
    }
    int ii = (int)lroundf(idx);
    snprintf(r, sizeof(r), "%d", ii);
    ui_scalebar_set(O.sun_bar, fminf(1, idx / 11), UI_RAMP_SUN[uv_band(ii)], r);
    if (lux >= 1000) lv_label_set_text_fmt(O.sun_val, "%dk", (int)lroundf(lux / 1000));
    else lv_label_set_text_fmt(O.sun_val, "%d", (int)lroundf(lux));
    lv_label_set_text(O.sun_unit, "lux");

    /* outdoor air: our sensor when it reports, else the OWM estimate for the area */
    ui_air_t air;
    ui_out_air(s, &air);
    lv_label_set_text(O.v_air, air.verdict);
    ui_scalebar_set(O.air_bar, air.src ? air.frac : 0, air.rgb, NULL);
    /* the caption: the index itself (the PM2.5 it comes from is on the Particles tile) */
    if (air.src == AIR_STATION && isfinite(lv->v[M_OUT_AQI]))
        lv_label_set_text_fmt(O.air_cap, "Air quality index %d", (int)lroundf(lv->v[M_OUT_AQI]));
    else lv_label_set_text(O.air_cap, air.src == AIR_OWM ? "Area estimate" : "");
    ui_bigval_fit(O.air_val, air.name, 244);                    /* "Very unhealthy" steps down to fit */
    lv_obj_set_style_text_color(O.air_val, lv_color_hex(air.stale ? UI_WHITE : lighten(air.rgb, 0.4f)), 0);
    lv_label_set_text(O.air_unit, "");

    /* particles: the node's sizes; without it, the area PM2.5 at the area index's level (tiles agree) */
    const bool node = s->q[M_OUT_PM25] != Q_NONE || s->q[M_OUT_PM10] != Q_NONE || s->q[M_OUT_PM1] != Q_NONE;
    const bool area = !node && air.src == AIR_OWM && isfinite(air.pm25);
    int worst = -1;
    bool pm_any_live = false;
    for (int i = 0; i < NPM; i++) {
        const metric_id_t m = PM_IDS[i];
        float v = node ? lv->v[m] : area && m == M_OUT_PM25 ? air.pm25 : NAN;
        const bool has = (node ? s->q[m] != Q_NONE : area) && isfinite(v);
        const bool live = node ? ui_live(s, m) : has && !air.stale;
        pm_any_live |= live;
        const metric_level_t *l = has ? metric_level(m, v) : NULL;
        const uint32_t rgb = area ? air.rgb : l ? l->rgb : UI_RGB_OFF;
        ui_levelbar_set(O.pm_bar[i], has ? v / 50 : 0, live && has ? rgb : UI_RGB_OFF);
        if (has) lv_label_set_text_fmt(O.pm_val[i], "%d", (int)lroundf(v));
        else lv_label_set_text(O.pm_val[i], "--");
        if (l && (m == M_OUT_PM25 || m == M_OUT_PM10)) {
            int k = (int)(l - metric_def(m)->levels);
            if (k > worst) worst = k;
        }
    }
    if (area) worst = air.tier;                                  /* 0..4, the same steps */
    static const char *const PMV[] = {"Very clean", "Acceptable", "Elevated", "High", "Very high", "Hazardous"};
    /* kind from the size mix: PM2.5 most of PM10 = fine, a small share = coarse */
    const float f25 = lv->v[M_OUT_PM25], f10 = lv->v[M_OUT_PM10];
    const char *kind = NULL;
    if (node && worst >= 2 && ui_live(s, M_OUT_PM25) && ui_live(s, M_OUT_PM10) && f10 > 0) {
        const float ratio = f25 / f10;
        kind = ratio >= 0.6f ? "mostly fine particles" : ratio < 0.4f ? "mostly coarse dust" : NULL;
    }
    if (worst < 0) lv_label_set_text(O.v_pm, "No data");
    else if (kind) lv_label_set_text_fmt(O.v_pm, "%s, %s", PMV[worst], kind);
    else lv_label_set_text(O.v_pm, PMV[worst]);
    if (area) lv_label_set_text(O.pm_cap, "\xC2\xB5g/m\xC2\xB3 \xC2\xB7 area estimate");
    else if (ui_live(s, M_IN_PM25))                              /* the Bedroom tile's mirror: "outside is 18" */
        lv_label_set_text_fmt(O.pm_cap, "\xC2\xB5g/m\xC2\xB3 \xC2\xB7 bedroom is %d", (int)lroundf(lv->v[M_IN_PM25]));
    else lv_label_set_text(O.pm_cap, "\xC2\xB5g/m\xC2\xB3");

    /* offline pass: a reading older than 5 min stays, dimmed, no level colours, "since" shown */
    static const metric_id_t TM[8] = {M_OUT_TEMP, M_OUT_HUM, M_OUT_WIND, M_OUT_PRESS, M_OUT_RAIN, M_OUT_LUX, M_COUNT, M_COUNT};
    lv_obj_t *const V[8] = {O.v_temp, O.v_hum, O.v_wind, O.v_press, O.v_rain, O.v_sun, O.v_air, O.v_pm};
    lv_obj_t *const VAL[8] = {O.temp_val, O.hum_val, O.wind_val, O.press_val, O.rain_val, O.sun_val, O.air_val, NULL};
    for (int i = 0; i < 8; i++) {
        bool off;
        if (i == 4 && !gauge) {                    /* rain from OWM */
            off = !s->wx_live;
            ui_fmt_hm(w->updated, r, sizeof(r));
            if (w->ok) snprintf(b, sizeof(b), "Forecast offline since %s", r);
            else snprintf(b, sizeof(b), "No forecast yet");
        } else if (i == 6) {
            off = air.stale;
            if (off && air.src == AIR_STATION) ui_offline_text(s, M_OUT_AQI, b, sizeof(b));
            else if (off && air.src == AIR_OWM) { ui_fmt_hm(w->updated, r, sizeof(r)); snprintf(b, sizeof(b), "Forecast offline since %s", r); }
            else snprintf(b, sizeof(b), "No data");
            if (air.src == AIR_NONE) lv_label_set_text(VAL[i], "--");
        } else if (i == 7) {                        /* particles: offline when no size is current */
            off = !pm_any_live;                     /* nothing at all reads as the other empty tiles: greyed, "No data" */
            if (node) ui_offline_text(s, M_OUT_PM25, b, sizeof(b));
            else if (area) { ui_fmt_hm(w->updated, r, sizeof(r)); snprintf(b, sizeof(b), "Forecast offline since %s", r); }
            else snprintf(b, sizeof(b), "No data");
        } else {
            off = !ui_live(s, TM[i]);
            if (off) ui_offline_text(s, TM[i], b, sizeof(b));
            if (s->q[TM[i]] == Q_NONE) lv_label_set_text(VAL[i], "--");
        }
        ui_tile_offline(O.tile[i], off);
        ui_tile_nodata(O.tile[i], i == 4 && !gauge ? !w->ok : i == 6 ? air.src == AIR_NONE : i == 7 ? !node && !area
                                  : s->q[TM[i]] == Q_NONE);
        if (off) lv_label_set_text(V[i], b);
    }
    /* some sizes offline, others not: dim just those (after the pass reset the tile) */
    if (node && pm_any_live)
        for (int i = 0; i < NPM; i++) ui_dim(O.pm_val[i], !ui_live(s, PM_IDS[i]));
}
