/*
 * ui_bedroom.c  -  Bedroom page
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_comp.h"
#include "ui_detail.h"
#include "metric_defs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define X(i) (648 + (i) * 308)
#define ROW(r) ((r) ? 440 : 96)
#define IW 244
#define HW 544              /* hero content width */
#define NCAPS 4

static const metric_id_t PM_IDS[4] = {M_IN_PM1, M_IN_PM25, M_IN_PM4, M_IN_PM10};

static struct {
    lv_obj_t *aqi, *aqi_box, *leaf, *status, *scale, *sentence, *tile[4];
    lv_obj_t *night_title, *night_sent, *night_span, *spark, *caps_box, *caps[NCAPS];
    lv_obj_t *v_co2, *gauge, *co2_val, *co2_cap;
    lv_obj_t *v_pm, *pm_bar[4], *pm_val[4], *pm_cap;
    lv_obj_t *v_temp, *temp_bar, *temp_val, *temp_unit, *temp_caps[3];
    lv_obj_t *v_hum, *hum_bar, *hum_val, *hum_unit;
} B;

static void margin_top(lv_obj_t *o, int32_t m) { lv_obj_set_style_margin_top(o, m, 0); }

/* wrapped paragraph: fixed width, line height lh × px */
static lv_obj_t *para(lv_obj_t *parent, ui_weight_t w, int32_t px, float lh)
{
    lv_obj_t *l = ui_label(parent, "", w, px, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_width(l, HW);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    int32_t extra = (int32_t)lroundf(px * (lh - 1.2f));
    lv_obj_set_style_text_line_space(l, extra, 0);
    lv_obj_set_style_pad_top(l, extra / 2, 0);              /* half-leading above the first line */
    lv_obj_set_style_pad_bottom(l, extra - extra / 2, 0);   /* ... and below the last */
    return l;
}

/* level of a value, falling back to the PM2.5 scale (PM1 / PM4 have none of their own) */
static const metric_level_t *level_of(metric_id_t m, float v)
{
    const metric_level_t *l = metric_level(m, v);
    return l ? l : metric_level(M_IN_PM25, v);
}

static int level_idx(metric_id_t m, float v)
{
    const metric_def_t *d = metric_def(m);
    const metric_level_t *l = metric_level(m, v);
    return l ? (int)(l - d->levels) : 0;
}

/* ---------------------------------------------------------------- build */
static void on_tile(lv_event_t *e) { ui_detail_open((metric_id_t)(intptr_t)lv_event_get_user_data(e), PAGE_BEDROOM); }

static void build_hero(lv_obj_t *t)
{
    lv_obj_t *card = ui_card(t, 32, 96, 600, 672, UI_OPA_GLASS, UI_RADIUS);
    ui_tap(card, on_tile, (void *)(intptr_t)M_IN_AQI);           /* the air card opens the AQI history */
    lv_obj_t *col = ui_col(card, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, 28, 26);

    ui_card_label(col, &img_li_bed_20, "Bedroom air");

    lv_obj_t *row = ui_row(col, 22, LV_FLEX_ALIGN_CENTER);
    margin_top(row, 18);
    /* line-height .9: a 115 px line box with the 154 px label centred in it (-20 px) */
    lv_obj_t *ab = ui_box(row, 0, 0, LV_SIZE_CONTENT, 115);
    ui_overflow(ab, 24);
    B.aqi_box = ab;
    B.aqi = ui_label(ab, "", UI_W300, 128, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_text_letter_space(B.aqi, -3, 0);
    lv_obj_set_y(B.aqi, -20);
    lv_obj_t *rc = ui_col(row, 4, LV_FLEX_ALIGN_START);
    lv_obj_t *sr = ui_row(rc, 10, LV_FLEX_ALIGN_CENTER);
    B.leaf = ui_icon(sr, &img_li_leaf_34, UI_GOOD, LV_OPA_COVER);
    B.status = ui_label(sr, "", UI_W600, 40, UI_WHITE, LV_OPA_COVER);
    ui_label(rc, "Indoor air quality index", UI_W500, 20, UI_WHITE, UI_OPA_T2);

    lv_obj_t *sb = ui_box(col, 0, 0, HW, 26);
    margin_top(sb, 26);
    B.scale = ui_scalebar(sb, 0, 0, HW, UI_RAMP_AIR, 6);
    static const char *const LV5[] = {"Good", "Moderate", "Poor", "Unhealthy", "Hazardous"};
    margin_top(ui_caps_row(col, 0, 0, HW, LV5, 5, NULL), 8);

    B.sentence = para(col, UI_W500, 22, 1.4f);
    margin_top(B.sentence, 22);

    lv_obj_t *div = ui_card(col, 0, 0, HW, 1, UI_OPA_LINE, 0);
    lv_obj_set_style_margin_top(div, 22, 0);
    lv_obj_set_style_margin_bottom(div, 18, 0);

    lv_obj_t *hr = ui_box(col, 0, 0, HW, 22);
    lv_obj_t *ln = ui_card_label(hr, &img_li_moon_20, "Last night");
    lv_obj_align(ln, LV_ALIGN_LEFT_MID, 0, 0);
    B.night_title = lv_obj_get_child(ln, -1);
    B.night_span = ui_label(hr, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_align(B.night_span, LV_ALIGN_RIGHT_MID, 0, 0);

    B.night_sent = para(col, UI_W600, 21, 1.35f);
    margin_top(B.night_sent, 10);

    lv_obj_t *spb = ui_box(col, 0, 0, HW, 130);
    margin_top(spb, 14);
    B.spark = ui_spark(spb, 0, 0, HW, 130);

    B.caps_box = ui_box(col, 0, 0, HW, 20);
    margin_top(B.caps_box, 4);
    for (int i = 0; i < NCAPS; i++) B.caps[i] = ui_label(B.caps_box, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
}

void ui_bedroom_create(lv_obj_t *t)
{
    ui_topbar(t, &img_li_bed_24, "Bedroom", true);
    build_hero(t);
    lv_obj_t *c;

    c = ui_tile(t, X(0), ROW(0), &img_li_co2_20, "CO\xE2\x82\x82", &B.v_co2);
    B.tile[0] = c;
    B.gauge = ui_gauge(c, (292 - 190) / 2, 112, 190, 16, false, false);
    ui_center_value(c, 112, 190, 44, &B.co2_val, &B.co2_cap);

    c = ui_tile(t, X(1), ROW(0), &img_li_sparkle_20, "Particles", &B.v_pm);
    B.tile[1] = c;
    static const char *const PMN[4] = {"PM1", "PM2.5", "PM4", "PM10"};
    for (int i = 0; i < 4; i++) {
        int32_t y = 132 + i * 34;
        lv_obj_t *k = ui_label(c, PMN[i], UI_W500, 16, UI_WHITE, UI_OPA_T2);
        lv_obj_set_pos(k, 24, y);
        B.pm_bar[i] = ui_levelbar(c, IW - 80 - 54, 10);   /* label 80 | bar | 10 gap + value 44 */
        lv_obj_set_pos(B.pm_bar[i], 24 + 80, y + 5);
        B.pm_val[i] = ui_label(c, "", UI_W600, 18, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_width(B.pm_val[i], 44);
        lv_obj_set_style_text_align(B.pm_val[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(B.pm_val[i], 24 + IW - 44, y - 2);
    }
    B.pm_cap = ui_label(c, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(B.pm_cap, 24, 132 + 4 * 34 + 4);
    /* each size row opens its own history (the rest of the tile opens PM2.5) */
    for (int i = 0; i < 4; i++) {
        lv_obj_t *hit = ui_box(c, 12, 132 + i * 34 - 8, 292 - 24, 34);
        lv_obj_set_style_bg_color(hit, lv_color_white(), 0);
        lv_obj_set_style_radius(hit, 10, 0);
        ui_tap(hit, on_tile, (void *)(intptr_t)PM_IDS[i]);
    }

    c = ui_tile(t, X(0), ROW(1), &img_li_thermo_20, "Temperature", &B.v_temp);
    B.tile[2] = c;
    B.temp_bar = ui_softbar(c, 24, 150, IW);
    static const char *const TC[3] = {"14\xC2\xB0", "Best for sleep 18\xE2\x80\x93" "20\xC2\xB0", "28\xC2\xB0"};
    ui_caps_row(c, 24, 172, IW, TC, 3, B.temp_caps);          /* re-labelled in the shown unit */
    ui_bigval(c, &B.temp_val, &B.temp_unit);

    c = ui_tile(t, X(1), ROW(1), &img_li_drop_20, "Humidity", &B.v_hum);
    B.tile[3] = c;
    B.hum_bar = ui_softbar(c, 24, 150, IW);
    static const char *const HC[3] = {"Dry", "40\xE2\x80\x93" "60%", "Damp"};
    ui_caps_row(c, 24, 172, IW, HC, 3, NULL);
    ui_bigval(c, &B.hum_val, &B.hum_unit);

    static const metric_id_t TM[4] = {M_IN_CO2, M_IN_PM25, M_IN_TEMP, M_IN_HUM};
    for (int i = 0; i < 4; i++) ui_tap(B.tile[i], on_tile, (void *)(intptr_t)TM[i]);
}

/* ---------------------------------------------------------------- update */
static void thousands(int v, char *buf, size_t n)
{
    if (v >= 1000) snprintf(buf, n, "%d,%03d", v / 1000, v % 1000);
    else snprintf(buf, n, "%d", v);
}

static void update_night(const ui_state_t *s)
{
    char a[16], b[16], p[16], buf[160];
    ui_fmt_hm(s->night_t0, a, sizeof(a));
    ui_fmt_hm(s->night_t1, b, sizeof(b));
    snprintf(buf, sizeof(buf), "%s \xE2\x80\x93 %s", a, b);
    lv_label_set_text(B.night_span, buf);

    /* between 22:00 and 07:30 the night is still going: "Tonight", present tense */
    bool ongoing = s->now - s->night_t1 < 120;
    lv_label_set_text(B.night_title, ongoing ? "Tonight" : "Last night");
    if (s->night_n < 2 || !isfinite(s->peak)) {
        lv_label_set_text(B.night_sent, ongoing ? "No CO\xE2\x82\x82 data yet tonight." : "No CO\xE2\x82\x82 data for last night.");
    } else {
        int pk = (int)lroundf(s->peak / 10) * 10;
        thousands(pk, p, sizeof(p));
        ui_fmt_hm(s->peak_t, a, sizeof(a));
        if (s->peak >= 1000)
            snprintf(buf, sizeof(buf), "CO\xE2\x82\x82 %s %s ppm by %s. Leaving the door ajar keeps it lower.",
                     ongoing ? "has reached" : "rose to", p, a);
        else if (ongoing)
            snprintf(buf, sizeof(buf), "CO\xE2\x82\x82 has stayed below 1,000 ppm so far. The room is fresh.");
        else
            snprintf(buf, sizeof(buf), "CO\xE2\x82\x82 peaked at %s ppm at %s. The room stayed fresh all night.", p, a);
        lv_label_set_text(B.night_sent, buf);
    }
    ui_spark_set(B.spark, s->night_co2, s->night_n, 400, 1400, 1000, "1000 ppm");

    /* hour captions at their real place on the time axis (22:00, 01:00, 04:00, 07:00) */
    float span = (float)(s->night_t1 - s->night_t0);
    for (int i = 0; i < NCAPS; i++) {
        time_t t = s->night_t0 + (time_t)i * 3 * 3600;
        bool show = span > 0 && t <= s->night_t1;
        lv_obj_set_hidden(B.caps[i], !show);
        if (!show) continue;
        ui_fmt_hm(t, a, sizeof(a));
        lv_label_set_text(B.caps[i], a);
        lv_obj_update_layout(B.caps[i]);
        int32_t w = lv_obj_get_width(B.caps[i]);
        int32_t x = (int32_t)lroundf((float)(t - s->night_t0) / span * HW) - (i ? w / 2 : 0);
        if (x + w > HW) x = HW - w;
        lv_obj_set_x(B.caps[i], x);
    }
}

/* "--" for a metric that never reported; else its (possibly old) value */
#define HAS(m) (s->q[m] != Q_NONE)

void ui_bedroom_update(const ui_state_t *s)
{
    const live_snapshot_t *lv = &s->live;
    char b[160];

    /* hero: status from current readings only (CO2, PM2.5, PM10) */
    float aqi = lv->v[M_IN_AQI], co2 = lv->v[M_IN_CO2], pm = lv->v[M_IN_PM25], T = lv->v[M_IN_TEMP];
    uint32_t col;
    int lvl;
    lv_label_set_text(B.status, ui_room_status(s, &col, &lvl));
    lv_obj_set_style_image_recolor(B.leaf, lv_color_hex(col), 0);
    lv_image_set_src(B.leaf, HAS(M_IN_AQI) ? &img_li_leaf_34 : &img_li_help_30);   /* "?": nothing yet */
    if (HAS(M_IN_AQI)) lv_label_set_text_fmt(B.aqi, "%d", (int)lroundf(aqi));
    else lv_label_set_text(B.aqi, "--");
    const metric_level_t *al = metric_level(M_IN_AQI, aqi);
    ui_scalebar_set(B.scale, HAS(M_IN_AQI) ? aqi / 300 : 0, al ? al->rgb : UI_RGB_OFF, NULL);
    ui_dim(B.aqi_box, !ui_live(s, M_IN_AQI));
    ui_dim(B.scale, !ui_live(s, M_IN_AQI));

    int ic = ui_live(s, M_IN_CO2) ? level_idx(M_IN_CO2, co2) : 0;
    int ip = ui_live(s, M_IN_PM25) ? level_idx(M_IN_PM25, pm) : 0;
    if (ui_live(s, M_IN_PM10)) { int k = level_idx(M_IN_PM10, lv->v[M_IN_PM10]); if (k > ip) ip = k; }
    if (lvl < 0) {
        char o[40];
        ui_offline_text(s, M_IN_CO2, o, sizeof(o));
        if (s->q[M_IN_CO2] == Q_NONE) snprintf(b, sizeof(b), "No readings from the bedroom sensor yet.");
        else snprintf(b, sizeof(b), "Bedroom sensor offline since %s. Showing its last readings.", o + strlen("Offline since "));
    } else {
        const char *air = ic == 0 && ip == 0 ? "CO\xE2\x82\x82 and particles are low."
                        : ic >= ip ? (ic >= 3 ? "CO\xE2\x82\x82 is high." : ic >= 2 ? "CO\xE2\x82\x82 is building up." : "CO\xE2\x82\x82 is a little raised.")
                        : (ip >= 2 ? "There are a lot of particles in the air." : "Particles are a little raised.");
        /* the air decides the sentence; temperature has its own tile */
        const bool bad_out = ui_wx_outdoor_air_bad(&s->wx, lv, s->now);
        const char *sleep = ic >= 2 && bad_out ? "Air out for 10 minutes, then close: the air outside is poor."
                          : ic >= 3 ? "Open windows and the door now."
                          : ic >= 2 ? "Open a window before bed."
                          : ip >= 3 ? "Run the purifier before bed."
                          : ic == 0 && ip == 0 ? "Great conditions for sleep."
                          : "Fine for sleep.";
        snprintf(b, sizeof(b), "%s %s", air, sleep);
    }
    lv_label_set_text(B.sentence, b);
    lv_obj_set_style_text_color(B.sentence, lv_color_hex(lvl < 0 ? UI_WARN : UI_WHITE), 0);

    update_night(s);

    /* CO2 */
    const metric_level_t *cl = HAS(M_IN_CO2) ? metric_level(M_IN_CO2, co2) : NULL;
    if (cl) snprintf(b, sizeof(b), "%s. %s", cl->name, level_idx(M_IN_CO2, co2) == 0 ? "Air is fresh" : cl->advice);
    else snprintf(b, sizeof(b), "No data");
    lv_label_set_text(B.v_co2, b);
    ui_gauge_set(B.gauge, HAS(M_IN_CO2) ? (co2 - 400) / 1600 : 0, cl ? cl->rgb : UI_RGB_OFF);
    if (HAS(M_IN_CO2)) metric_fmt(M_IN_CO2, co2, b, sizeof(b));
    else snprintf(b, sizeof(b), "--");
    lv_label_set_text(B.co2_val, b);
    lv_label_set_text(B.co2_cap, "ppm");

    /* particles: the worst of PM2.5 / PM10 sets the verdict; a row that went offline turns grey */
    int worst = -1;
    bool pm_any_live = false;
    for (int i = 0; i < 4; i++) {
        metric_id_t m = PM_IDS[i];
        float v = lv->v[m];
        bool has = HAS(m) && isfinite(v), live = ui_live(s, m);
        pm_any_live |= live;
        const metric_level_t *l = has ? level_of(m, v) : NULL;
        ui_levelbar_set(B.pm_bar[i], has ? v / 50 : 0, live && l ? l->rgb : UI_RGB_OFF);
        if (has) lv_label_set_text_fmt(B.pm_val[i], "%d", (int)lroundf(v));
        else lv_label_set_text(B.pm_val[i], "--");
        if (has && (m == M_IN_PM25 || m == M_IN_PM10)) {
            int k = level_idx(m, v);
            if (k > worst) worst = k;
        }
    }
    static const char *const PMV[] = {"Very clean", "Acceptable", "Sensitive people take care", "Unhealthy. Run the purifier",
                                      "Very unhealthy. Run the purifier", "Hazardous. Run the purifier"};
    lv_label_set_text(B.v_pm, worst < 0 ? "No data" : PMV[worst]);
    ui_air_t air;
    ui_out_air(s, &air);
    if (isfinite(air.pm25) && !air.stale)
        lv_label_set_text_fmt(B.pm_cap, "\xC2\xB5g/m\xC2\xB3 \xC2\xB7 %s %d", air.src == AIR_STATION ? "outside is" : "area est.", (int)lroundf(air.pm25));
    else lv_label_set_text(B.pm_cap, "\xC2\xB5g/m\xC2\xB3");

    /* temperature: best for sleep 18-20 °C */
    lv_label_set_text(B.v_temp, !HAS(M_IN_TEMP) ? "No data"
                              : T > 24 ? "Too warm for sleeping" : T > 20.5f ? "A bit warm for sleeping"
                              : T >= 17.5f ? "Just right for sleep" : T >= 15 ? "A bit cool for sleeping" : "Too cold for sleeping");
    ui_softbar_set(B.temp_bar, HAS(M_IN_TEMP) ? (T - 14) / 14 : 0, HAS(M_IN_TEMP), 4.0f / 14, 6.0f / 14);
    if (HAS(M_IN_TEMP)) metric_fmt(M_IN_TEMP, T, b, sizeof(b));
    else snprintf(b, sizeof(b), "--");
    lv_label_set_text(B.temp_val, b);
    lv_label_set_text(B.temp_unit, u_temp_unit());
    lv_label_set_text_fmt(B.temp_caps[0], "%d\xC2\xB0", (int)lroundf(u_temp(14)));
    lv_label_set_text_fmt(B.temp_caps[1], "Best for sleep %d\xE2\x80\x93%d\xC2\xB0", (int)lroundf(u_temp(18)), (int)lroundf(u_temp(20)));
    lv_label_set_text_fmt(B.temp_caps[2], "%d\xC2\xB0", (int)lroundf(u_temp(28)));

    /* humidity: 40-60 % */
    float RH = lv->v[M_IN_HUM];
    lv_label_set_text(B.v_hum, !HAS(M_IN_HUM) ? "No data" : RH < 30 ? "Too dry" : RH < 40 ? "A bit dry"
                             : RH <= 60 ? "Comfortable" : RH <= 70 ? "A bit damp" : "Too damp");
    ui_softbar_set(B.hum_bar, HAS(M_IN_HUM) ? RH / 100 : 0, HAS(M_IN_HUM), 0.4f, 0.6f);
    if (HAS(M_IN_HUM)) lv_label_set_text_fmt(B.hum_val, "%d", (int)lroundf(RH));
    else lv_label_set_text(B.hum_val, "--");
    lv_label_set_text(B.hum_unit, "%");

    /* offline pass: the tile keeps its last value, dimmed, and says since when */
    static const metric_id_t TM[4] = {M_IN_CO2, M_IN_PM25, M_IN_TEMP, M_IN_HUM};
    lv_obj_t *const V[4] = {B.v_co2, B.v_pm, B.v_temp, B.v_hum};
    for (int i = 0; i < 4; i++) {
        bool off = i == 1 ? !pm_any_live : !ui_live(s, TM[i]);
        ui_tile_offline(B.tile[i], off);
        ui_tile_nodata(B.tile[i], i == 1 ? !HAS(M_IN_PM25) : !HAS(TM[i]));
        if (off) { ui_offline_text(s, TM[i], b, sizeof(b)); lv_label_set_text(V[i], b); }
    }
    /* some PM rows offline, others not: dim just those (after the pass reset the tile) */
    if (pm_any_live)
        for (int i = 0; i < 4; i++) ui_dim(B.pm_val[i], !ui_live(s, PM_IDS[i]));
}
