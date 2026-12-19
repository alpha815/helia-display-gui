/*
 * ui_home.c  -  Home page
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_chart24.h"
#include "ui_life.h"
#include "ui_plan.h"
#include "metric_defs.h"
#include "ui_comp.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define NDAYS 5

static const lv_image_dsc_t *const WX104[UI_WX_COUNT] = UI_WX_TABLE_104;
static const lv_image_dsc_t *const WX60[UI_WX_COUNT] = UI_WX_TABLE_60;

static struct {
    lv_obj_t *cw_label, *cw_icon, *cw_temp, *cw_cond, *cw_feels, *cw_hilo, *cw_summary;
    lv_obj_t *aq_dot, *aq_txt, *aq_key, *wind_txt, *wind_arrow, *hum_txt, *press_txt, *press_arrow;
    lv_obj_t *m4_key, *uv_dot;       /* the 4th column: UV from the forecast, else pressure */
    lv_obj_t *m_col[4];              /* air quality, wind, humidity, UV / pressure: dimmed one by one when offline */
    lv_obj_t *bed_card, *bed_pill, *bed_dot, *bed_status, *bed_temp, *bed_tbox, *bed_leaf, *bed_note;
    lv_obj_t *mini_col[3], *mini_val[3], *mini_bar[3];
    struct { lv_obj_t *card, *name, *drop, *pop, *icon, *hi, *lo; } day[NDAYS];
    bool pulsing;
    lv_obj_t *sunset, *sunrise, *chart;
    lv_obj_t *tips_title, *day_pill, *day_txt;
    lv_obj_t *tip_bg[PLAN_TIPS], *tip_ic[PLAN_TIPS], *tip_key[PLAN_TIPS], *tip[PLAN_TIPS];
    time_t plan_day;
} H;

/* text in a box of px height, the label centred in it */
static lv_obj_t *label_lh1(lv_obj_t *parent, const char *txt, ui_weight_t w, int32_t px, int32_t letter, lv_obj_t **label)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, false);
    lv_obj_set_size(box, LV_SIZE_CONTENT, px);
    ui_overflow(box, px / 4);
    lv_obj_t *l = ui_label(box, txt, w, px, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_text_letter_space(l, letter, 0);
    lv_obj_set_y(l, (px - lv_font_get_line_height(ui_font(w, px))) / 2);
    *label = l;
    return box;
}

static void margin_top(lv_obj_t *o, int32_t m) { lv_obj_set_style_margin_top(o, m, 0); }

/* ---------------------------------------------------------------- build */
static void build_topbar(lv_obj_t *t) { ui_topbar(t, &img_li_home_24, "Home", false); }

static lv_obj_t *metric(lv_obj_t *parent, const char *k, lv_obj_t **v_row)
{
    lv_obj_t *c = ui_col(parent, 0, LV_FLEX_ALIGN_START);
    ui_label(c, k, UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_t *r = ui_row(c, 6, LV_FLEX_ALIGN_CENTER);
    margin_top(r, 6);
    *v_row = r;
    return c;
}

/* navigation: Current weather → Outside, Bedroom → Bedroom, a day / the 24 h chart → Forecast */
static void go_page(lv_event_t *e) { ui_goto((ui_page_t)(intptr_t)lv_event_get_user_data(e)); }
static void go_day(lv_event_t *e)
{
    ui_forecast_select_day((int)(intptr_t)lv_event_get_user_data(e));
    ui_goto(PAGE_FORECAST);
}

static void build_current(lv_obj_t *t)
{
    lv_obj_t *card = ui_card(t, 32, 96, 816, 300, UI_OPA_GLASS, UI_RADIUS);
    ui_tap(card, go_page, (void *)(intptr_t)PAGE_OUTSIDE);
    /* the card clips: the pot runs off its bottom edge */
    lv_obj_t *col = ui_col(card, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, 28, 20);
    lv_obj_set_width(col, 520);
    H.cw_label = ui_card_label(col, NULL, "Current weather");
    H.cw_label = lv_obj_get_child(H.cw_label, 0);
    lv_obj_set_width(H.cw_label, 520);                      /* "<place> · Current weather · updated 18:05" */
    lv_label_set_long_mode(H.cw_label, LV_LABEL_LONG_MODE_DOTS);

    lv_obj_t *r = ui_row(col, 12, LV_FLEX_ALIGN_CENTER);
    margin_top(r, 4);
    /* icon box: 104 + the line's descent below it = 110 */
    lv_obj_t *ib = ui_box(r, 0, 0, 104, 110);
    H.cw_icon = ui_icon(ib, WX104[UI_WX_SUN], 0, 0);
    label_lh1(r, "--", UI_W300, 104, -3, &H.cw_temp);
    lv_obj_t *c3 = ui_col(r, 4, LV_FLEX_ALIGN_START);
    lv_obj_set_style_margin_left(c3, 14, 0);
    H.cw_cond = ui_label(c3, "", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    H.cw_feels = ui_label(c3, "", UI_W500, 20, UI_WHITE, UI_OPA_T2);
    H.cw_hilo = ui_label(c3, "", UI_W500, 20, UI_WHITE, UI_OPA_T2);

    H.cw_summary = ui_label(col, "", UI_W500, 20, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_width(H.cw_summary, 488);   /* nominal 480; LVGL rounds glyph advances up */
    lv_obj_set_style_text_line_space(H.cw_summary, 2, 0);   /* line-height 1.3 */
    margin_top(H.cw_summary, 8);

    lv_obj_t *mr = ui_row(col, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_width(mr, 480);
    lv_obj_set_flex_align(mr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    margin_top(mr, 16);
    lv_obj_t *v;
    H.m_col[0] = metric(mr, "Air quality", &v);
    H.aq_key = lv_obj_get_child(H.m_col[0], 0);
    H.aq_dot = ui_card(v, 0, 0, 10, 10, LV_OPA_COVER, 5);
    H.aq_txt = ui_label(v, "", UI_W600, 24, UI_WHITE, LV_OPA_COVER);
    H.m_col[1] = metric(mr, "Wind", &v);
    H.wind_txt = ui_label(v, "", UI_W600, 24, UI_WHITE, LV_OPA_COVER);
    H.wind_arrow = ui_icon(v, &img_li_up_18, 0, 0);
    H.m_col[2] = metric(mr, "Humidity", &v);
    H.hum_txt = ui_label(v, "", UI_W600, 24, UI_WHITE, LV_OPA_COVER);
    H.m_col[3] = metric(mr, "UV", &v);
    H.m4_key = lv_obj_get_child(H.m_col[3], 0);
    H.uv_dot = ui_card(v, 0, 0, 10, 10, LV_OPA_COVER, 5);
    H.press_txt = ui_label(v, "", UI_W600, 24, UI_WHITE, LV_OPA_COVER);
    H.press_arrow = ui_icon(v, &img_li_up_16, 0, 0);
    /* buddy + in-card weather, below the text */
    ui_life_create(card, H.cw_icon);
}

static void build_bedroom(lv_obj_t *t)
{
    lv_obj_t *card = ui_card(t, 864, 96, 384, 300, UI_OPA_GLASS, UI_RADIUS);
    ui_tap(card, go_page, (void *)(intptr_t)PAGE_BEDROOM);
    H.bed_card = card;
    lv_obj_t *col = ui_col(card, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, 24, 24);
    lv_obj_set_width(col, 336);

    lv_obj_t *hr = ui_row(col, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(hr, 336);
    lv_obj_set_flex_align(hr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_card_label(hr, &img_li_bed_22, "Bedroom");
    H.bed_pill = ui_row(hr, 8, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(H.bed_pill, 34);
    lv_obj_set_style_pad_hor(H.bed_pill, 14, 0);
    lv_obj_set_style_radius(H.bed_pill, 17, 0);
    lv_obj_set_style_bg_opa(H.bed_pill, 56, 0);
    H.bed_dot = ui_card(H.bed_pill, 0, 0, 10, 10, LV_OPA_COVER, 5);
    H.bed_status = ui_label(H.bed_pill, "", UI_W600, 17, UI_WHITE, LV_OPA_COVER);

    lv_obj_t *tb = label_lh1(col, "--", UI_W300, 84, -2, &H.bed_temp);
    margin_top(tb, 16);
    H.bed_tbox = tb;

    lv_obj_t *nr = ui_row(col, 8, LV_FLEX_ALIGN_CENTER);
    margin_top(nr, 8);
    H.bed_leaf = ui_icon(nr, &img_li_leaf_18, UI_GOOD, LV_OPA_COVER);
    H.bed_note = ui_label(nr, "", UI_W500, 20, UI_WHITE, UI_OPA_T2);

    lv_obj_t *mr = ui_row(col, 16, LV_FLEX_ALIGN_START);
    lv_obj_set_width(mr, 336);
    margin_top(mr, 20);
    static const char *const K[3] = {"Humidity", "CO\xE2\x82\x82", "PM2.5"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *c = ui_col(mr, 0, LV_FLEX_ALIGN_START);
        H.mini_col[i] = c;
        lv_obj_set_flex_grow(c, 1);
        lv_obj_set_width(c, 1);
        ui_label(c, K[i], UI_W500, 16, UI_WHITE, UI_OPA_T2);
        H.mini_val[i] = ui_label(c, "--", UI_W600, 26, UI_WHITE, LV_OPA_COVER);
        margin_top(H.mini_val[i], 2);
        lv_obj_t *bar = ui_card(c, 0, 0, LV_PCT(100), 6, 56, 3);
        lv_obj_set_style_clip_corner(bar, true, 0);
        margin_top(bar, 10);
        H.mini_bar[i] = ui_card(bar, 0, 0, 0, 6, LV_OPA_COVER, 3);
    }
}

static void build_days(lv_obj_t *t)
{
    const int32_t dw = (816 - 4 * 12) / 5;
    for (int i = 0; i < NDAYS; i++) {
        lv_obj_t *card = ui_card(t, 32 + i * (dw + 12), 412, dw, 132, i ? UI_OPA_GLASS : UI_OPA_GLASS_HI, 24);
        ui_tap(card, go_day, (void *)(intptr_t)i);
        H.day[i].card = card;
        lv_obj_t *col = ui_col(card, 0, LV_FLEX_ALIGN_START);
        lv_obj_set_pos(col, 18, 16);
        lv_obj_t *hr = ui_row(col, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_width(hr, dw - 36);
        lv_obj_set_flex_align(hr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        H.day[i].name = ui_label(hr, "", UI_W700, 20, UI_WHITE, LV_OPA_COVER);
        lv_obj_t *pr = ui_row(hr, 2, LV_FLEX_ALIGN_CENTER);
        H.day[i].drop = ui_icon(pr, &img_li_drop_13, UI_WHITE, 0);
        H.day[i].pop = ui_label(pr, "", UI_W500, 16, UI_WHITE, UI_OPA_T3);
        lv_obj_t *br = ui_row(col, 6, LV_FLEX_ALIGN_CENTER);
        margin_top(br, 10);
        H.day[i].icon = ui_icon(br, WX60[UI_WX_SUN], 0, 0);
        lv_obj_t *tc = ui_col(br, 0, LV_FLEX_ALIGN_START);
        H.day[i].hi = ui_label(tc, "", UI_W600, 26, UI_WHITE, LV_OPA_COVER);
        H.day[i].lo = ui_label(tc, "", UI_W500, 20, UI_WHITE, UI_OPA_T3);
    }
}

static void build_24h(lv_obj_t *t)
{
    lv_obj_t *card = ui_card(t, 32, 560, 816, 208, UI_OPA_GLASS, UI_RADIUS);
    ui_tap(card, go_day, (void *)(intptr_t)0);
    lv_obj_t *hr = ui_row(card, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(hr, 24, 16);
    lv_obj_set_width(hr, 768);
    lv_obj_set_flex_align(hr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_card_label(hr, NULL, "Next 24 hours");
    lv_obj_t *sr = ui_row(hr, 16, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *a = ui_row(sr, 6, LV_FLEX_ALIGN_CENTER);
    ui_icon(a, &img_li_sunset_18, UI_SUN, LV_OPA_COVER);
    H.sunset = ui_label(a, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_t *b = ui_row(sr, 6, LV_FLEX_ALIGN_CENTER);
    ui_icon(b, &img_li_sunrise_18, UI_SUN, LV_OPA_COVER);
    H.sunrise = ui_label(b, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);

    H.chart = ui_chart24_create(card, 768, 160, &CHART24_HOME);
    lv_obj_set_pos(H.chart, 24, 38);
}

/* the day pill: this day is a day off after all (or a work day) */
static void on_day_pill(lv_event_t *e)
{
    (void)e;
    if (!H.plan_day) return;
    ui_plan_swap(H.plan_day);
    ui_reload();
}

static void build_tips(lv_obj_t *t)
{
    lv_obj_t *card = ui_card(t, 864, 412, 384, 356, UI_OPA_GLASS, UI_RADIUS);
    lv_obj_t *lb = ui_card_label(card, &img_li_sparkle_20, "For your day");
    lv_obj_set_pos(lb, 24, 18);
    H.tips_title = lv_obj_get_child(lb, 1);
    /* the planned day's type, top right: a tap swaps it for that date */
    H.day_pill = ui_row(card, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(H.day_pill, 12, 0);
    lv_obj_set_style_pad_ver(H.day_pill, 5, 0);
    lv_obj_set_style_radius(H.day_pill, 14, 0);
    lv_obj_set_style_bg_color(H.day_pill, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(H.day_pill, 40, 0);
    lv_obj_set_ext_click_area(H.day_pill, 10);
    H.day_txt = ui_label(H.day_pill, "", UI_W600, 15, UI_WHITE, LV_OPA_COVER);
    lv_obj_align(H.day_pill, LV_ALIGN_TOP_RIGHT, -20, 16);
    ui_tap(H.day_pill, on_day_pill, NULL);
    for (int i = 0; i < PLAN_TIPS; i++) {
        lv_obj_t *tile = ui_card(card, 24 + (i % 2) * 174, 58 + (i / 2) * 140, 162, 128, UI_OPA_TILE, 22);
        lv_obj_t *col = ui_col(tile, 0, LV_FLEX_ALIGN_START);
        lv_obj_set_pos(col, 16, 16);
        lv_obj_set_width(col, 130);
        H.tip_bg[i] = ui_card(col, 0, 0, 40, 40, LV_OPA_COVER, 20);
        H.tip_ic[i] = ui_icon(H.tip_bg[i], &img_li_umbrella_22, UI_PILL_TEXT, LV_OPA_COVER);
        lv_obj_center(H.tip_ic[i]);
        H.tip_key[i] = ui_label(col, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
        margin_top(H.tip_key[i], 12);
        H.tip[i] = ui_label(col, "", UI_W600, 21, UI_WHITE, LV_OPA_COVER);
        /* one line inside the tile; phrases are kept short (ui_plan.c), "…" if one ever is not */
        lv_obj_set_width(H.tip[i], 130);
        lv_obj_set_height(H.tip[i], lv_font_get_line_height(ui_font(UI_W600, 21)));
        lv_label_set_long_mode(H.tip[i], LV_LABEL_LONG_MODE_DOTS);
        margin_top(H.tip[i], 2);
    }
}

static void update_tips(const ui_state_t *s)
{
    plan_t p;
    ui_plan(s, &p);
    H.plan_day = p.day;
    lv_label_set_text(H.tips_title, p.title);
    lv_label_set_text(H.day_txt, p.work ? "Work day" : "Day off");
    for (int i = 0; i < PLAN_TIPS; i++) {
        const plan_tip_t *t = &p.tip[i];
        lv_obj_set_style_bg_color(H.tip_bg[i], lv_color_hex(t->accent ? t->accent : ui_plan_rgb(t->kind)), 0);
        lv_image_set_src(H.tip_ic[i], ui_plan_icon(t->kind));
        lv_label_set_text(H.tip_key[i], ui_plan_name(t->kind));
        lv_label_set_text(H.tip[i], t->text);
    }
}

void ui_home_create(lv_obj_t *tile)
{
    build_topbar(tile);
    build_current(tile);
    build_bedroom(tile);
    build_days(tile);
    build_24h(tile);
    build_tips(tile);
}

/* ---------------------------------------------------------------- update */
static uint32_t lighten(uint32_t rgb, float k)    /* towards white */
{
    uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
    r += (uint32_t)((255 - r) * k); g += (uint32_t)((255 - g) * k); b += (uint32_t)((255 - b) * k);
    return (r << 16) | (g << 8) | b;
}

static int level_index(metric_id_t m, float v)
{
    const metric_def_t *d = metric_def(m);
    const metric_level_t *l = metric_level(m, v);
    return l ? (int)(l - d->levels) : 0;
}

/* the confirmed indoor AQI level, worded after its driver; offline: grey */
const char *ui_room_status(const ui_state_t *s, uint32_t *rgb, int *level)
{
    /* per L_AQI level: Good, Moderate, Sensitive, Unhealthy, Very unhealthy, Hazardous */
    static const char *const CO2_S[] = {"Fresh air", "Fine air", "Stuffy", "Ventilate now", "Ventilate now", "Ventilate now"};
    static const char *const PM_S[] = {"Clean air", "Fine air", "Dusty air", "Poor air", "Very poor air", "Hazardous"};
    if (level) *level = s->room_lvl;
    if (s->room_lvl < 0) {
        if (rgb) *rgb = UI_RGB_OFF;
        return s->q[M_IN_AQI] == Q_STALE ? "Sensor offline" : "No data";
    }
    if (rgb) *rgb = metric_def(M_IN_AQI)->levels[s->room_lvl].rgb;
    return s->room_m == 0 ? CO2_S[s->room_lvl] : PM_S[s->room_lvl];
}

static void pulse_cb(void *o, int32_t v) { lv_obj_set_style_bg_opa(o, (lv_opa_t)v, 0); }   /* not style_opa: no layer */

/* by the confirmed level: warning = a border in its colour; alert = card glow + pulsing dot */
static void escalate(int lvl, uint32_t col)
{
    const int tier = lvl >= ALERT_ALARM ? 2 : lvl >= ALERT_WARN ? 1 : 0;
    lv_obj_set_style_border_width(H.bed_card, tier ? 3 : 0, 0);
    lv_obj_set_style_border_color(H.bed_card, lv_color_hex(col), 0);
    lv_obj_set_style_border_opa(H.bed_card, tier == 2 ? LV_OPA_COVER : 190, 0);
    lv_obj_set_style_shadow_width(H.bed_card, tier == 2 ? 36 : 0, 0);
    lv_obj_set_style_shadow_spread(H.bed_card, 2, 0);
    lv_obj_set_style_shadow_color(H.bed_card, lv_color_hex(col), 0);
    lv_obj_set_style_shadow_opa(H.bed_card, 190, 0);
    if (tier == 2 && !H.pulsing) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, H.bed_dot);
        lv_anim_set_exec_cb(&a, pulse_cb);
        lv_anim_set_values(&a, LV_OPA_COVER, 60);
        lv_anim_set_duration(&a, 800);
        lv_anim_set_reverse_duration(&a, 800);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_start(&a);
        H.pulsing = true;
    } else if (tier < 2 && H.pulsing) {
        lv_anim_delete(H.bed_dot, pulse_cb);
        lv_obj_set_style_bg_opa(H.bed_dot, LV_OPA_COVER, 0);
        H.pulsing = false;
    }
}

static void update_bedroom(const ui_state_t *s)
{
    const live_snapshot_t *lv = &s->live;
    char b[48];

    uint32_t col;
    int lvl;
    const char *status = ui_room_status(s, &col, &lvl);
    const bool off = lvl < 0;
    lv_label_set_text(H.bed_status, status);
    lv_obj_set_style_text_color(H.bed_status, lv_color_hex(off ? 0xE6EAF0 : lighten(col, 0.78f)), 0);
    lv_obj_set_style_bg_color(H.bed_pill, lv_color_hex(col), 0);
    lv_obj_set_style_bg_color(H.bed_dot, lv_color_hex(col), 0);
    lv_obj_set_style_image_recolor(H.bed_leaf, lv_color_hex(off ? UI_RGB_OFF : col), 0);
    lv_image_set_src(H.bed_leaf, s->q[M_IN_AQI] == Q_NONE && s->q[M_IN_CO2] == Q_NONE ? &img_li_help_20 : &img_li_leaf_18);
    escalate(lvl, col);
    ui_life_set_air(lvl >= ALERT_ALARM ? 2 : lvl >= ALERT_WARN ? 1 : 0, col);   /* the buddy feels it too */

    /* temperature: the last reading greyed when offline */
    if (s->q[M_IN_TEMP] == Q_NONE) snprintf(b, sizeof(b), "--");
    else { metric_fmt(M_IN_TEMP, lv->v[M_IN_TEMP], b, sizeof(b)); strcat(b, "\xC2\xB0"); }
    lv_label_set_text(H.bed_temp, b);
    ui_dim(H.bed_tbox, !ui_live(s, M_IN_TEMP));

    /* note: offline first, then air advice, then sleep comfort */
    const metric_id_t key = !ui_live(s, M_IN_CO2) ? M_IN_CO2 : M_IN_TEMP;
    if (off || !ui_live(s, M_IN_TEMP)) ui_offline_text(s, off ? key : M_IN_TEMP, b, sizeof(b));
    else if (lvl >= ALERT_WARN) {
        /* the advice, unless the pill already says it: then the concrete action */
        const metric_def_t *dm = metric_def(UI_ROOM_AIR[s->room_m]);
        const char *adv = dm->levels[lvl < dm->n_levels ? lvl : dm->n_levels - 1].advice;
        if (s->room_m == 0 && ui_wx_outdoor_air_bad(&s->wx, lv, s->now)) adv = "Air out 10 min, then close";
        else if (!strcmp(adv, status)) adv = s->room_m == 0 ? "Open windows and the door" : "Run the purifier";
        snprintf(b, sizeof(b), "%s", adv);
    }
    else {
        const float hi = lv->ok[M_IN_HEAT] ? lv->v[M_IN_HEAT] : lv->v[M_IN_TEMP];
        snprintf(b, sizeof(b), "%s", hi < 18 ? "A bit cool for sleep" : hi >= 24 ? "A bit warm for sleep" : "Great for sleep");
    }
    lv_label_set_text(H.bed_note, b);
    lv_obj_set_style_text_color(H.bed_note, lv_color_hex(off ? UI_WARN : UI_WHITE), 0);

    /* mini metrics: value + level bar, grey and faded when offline */
    static const metric_id_t MM[3] = {M_IN_HUM, M_IN_CO2, M_IN_PM25};
    static const float FULL[3] = {100, 2500, 65};
    for (int i = 0; i < 3; i++) {
        metric_id_t m = MM[i];
        float v = lv->v[m];
        if (s->q[m] == Q_NONE) snprintf(b, sizeof(b), "--");
        else if (m == M_IN_HUM) snprintf(b, sizeof(b), "%.0f%%", (double)v);
        else metric_fmt(m, v, b, sizeof(b));
        lv_label_set_text(H.mini_val[i], b);
        float p = s->q[m] != Q_NONE && isfinite(v) ? fminf(1, fmaxf(0, v / FULL[i])) : 0;
        lv_obj_set_width(H.mini_bar[i], LV_PCT((int32_t)lroundf(p * 100)));
        uint32_t c = m == M_IN_HUM ? 0x7FD3F7 : metric_def(m)->levels[level_index(m, v)].rgb;
        lv_obj_set_style_bg_color(H.mini_bar[i], lv_color_hex(ui_live(s, m) ? c : UI_RGB_OFF), 0);
        ui_dim(H.mini_col[i], !ui_live(s, m));
    }
}

/* station first; OWM when the station is offline; else the station's last value, dimmed */
static bool pick(const ui_state_t *s, metric_id_t m, float owm, bool owm_ok, float *v)
{
    if (ui_live(s, m)) { *v = s->live.v[m]; return true; }
    if (owm_ok && isfinite(owm)) { *v = owm; return true; }
    *v = s->q[m] == Q_STALE ? s->live.v[m] : NAN;
    return false;
}

void ui_home_update(const ui_state_t *s)
{
    const wx_snapshot_t *w = &s->wx;
    const live_snapshot_t *lv = &s->live;
    char b[160], t[16];


    /* current weather: numbers from the station; OWM gives the sky and stands in when offline */
    const bool st_live = ui_live(s, M_OUT_TEMP), wx = s->wx_live;
    char pl[56] = "";                                       /* "London · ": the place the card is for */
    if (w->ok && w->place[0]) snprintf(pl, sizeof(pl), "%s \xC2\xB7 ", w->place);
    if (st_live) {
        ui_fmt_hm(lv->t[M_OUT_TEMP], t, sizeof(t));
        snprintf(b, sizeof(b), "%sCurrent weather \xC2\xB7 updated %s", pl, t);
    } else if (wx) {
        ui_fmt_hm(w->updated, t, sizeof(t));
        snprintf(b, sizeof(b), s->q[M_OUT_TEMP] == Q_STALE ? "%sStation offline \xC2\xB7 forecast %s" : "%sCurrent weather \xC2\xB7 forecast %s", pl, t);
    } else {
        char o[40];
        ui_offline_text(s, M_OUT_TEMP, o, sizeof(o));
        snprintf(b, sizeof(b), "%s", o);
    }
    lv_label_set_text(H.cw_label, b);
    lv_obj_set_style_text_color(H.cw_label, lv_color_hex(st_live || s->q[M_OUT_TEMP] == Q_NONE ? UI_WHITE : UI_WARN), 0);
    lv_obj_set_style_text_opa(H.cw_label, st_live ? UI_OPA_T2 : LV_OPA_COVER, 0);

    const bool day = ui_wx_is_day(w, s->now);
    lv_image_set_src(H.cw_icon, WX104[w->ok ? ui_wx_icon(w->now.cond_id, day) : UI_WX_UNKNOWN]);
    float temp, feels;
    bool tl = pick(s, M_OUT_TEMP, w->now.temp, wx, &temp);
    bool fl = pick(s, M_OUT_HEAT, w->now.feels, wx, &feels);
    if (isfinite(temp)) snprintf(b, sizeof(b), "%d\xC2\xB0", (int)lroundf(u_temp(temp)));
    else snprintf(b, sizeof(b), "--");
    lv_label_set_text(H.cw_temp, b);
    ui_dim(H.cw_temp, !tl);
    /* OWM says "clear sky" day and night; by day (outside dawn) say Sunny */
    lv_label_set_text(H.cw_cond, w->now.cond_id == 800 && s->theme == SKY_CLEAR_DAY ? "Sunny" : w->cond_text);
    ui_dim(H.cw_cond, !wx);
    if (isfinite(feels)) snprintf(b, sizeof(b), "Feels like %d\xC2\xB0", (int)lroundf(u_temp(feels)));
    else snprintf(b, sizeof(b), "Feels like --");
    lv_label_set_text(H.cw_feels, b);
    ui_dim(H.cw_feels, !fl);
    if (s->n_days) snprintf(b, sizeof(b), "\xE2\x86\x91%d\xC2\xB0 \xE2\x86\x93%d\xC2\xB0", s->days[0].hi, s->days[0].lo);
    lv_label_set_text(H.cw_hilo, s->n_days ? b : "");
    ui_wx_summary(w, s->days, s->n_days, s->now, b, sizeof(b));
    lv_label_set_text(H.cw_summary, b);
    ui_dim(H.cw_summary, !wx);

    /* air quality: our sensor when it reports, else OWM's estimate for the area */
    ui_air_t air;
    ui_out_air(s, &air);
    lv_label_set_text(H.aq_key, air.src == AIR_OWM ? "Area air" : "Air quality");
    lv_obj_set_style_bg_color(H.aq_dot, lv_color_hex(air.rgb), 0);
    lv_label_set_text(H.aq_txt, air.name);
    ui_dim(H.m_col[0], air.stale);

    float v;
    bool ok = pick(s, M_OUT_WIND, w->now.wind_kmh, wx, &v);
    if (isfinite(v)) snprintf(b, sizeof(b), "%.*f %s", u_wind_dec(), (double)u_wind(fmaxf(0, v)), u_wind_unit());
    lv_label_set_text(H.wind_txt, isfinite(v) ? b : "--");
    float dir;
    pick(s, M_OUT_WDIR, w->now.wind_deg, wx, &dir);
    lv_obj_set_hidden(H.wind_arrow, !isfinite(dir));
    if (isfinite(dir)) lv_image_set_rotation(H.wind_arrow, (int32_t)lroundf(fmodf(dir + 180, 360) * 10));
    ui_dim(H.m_col[1], !ok);

    ok = pick(s, M_OUT_HUM, w->now.hum, wx, &v);
    if (isfinite(v)) snprintf(b, sizeof(b), "%.0f%%", (double)v);
    lv_label_set_text(H.hum_txt, isfinite(v) ? b : "--");
    ui_dim(H.m_col[2], !ok);

    /* UV now (the forecast's): its band colour and word; a provider without UV: pressure */
    const bool uv_ok = w->ok && isfinite(w->now.uv);
    lv_obj_set_hidden(H.uv_dot, !uv_ok);
    if (uv_ok) {
        const float uv = fmaxf(0, w->now.uv);
        lv_label_set_text(H.m4_key, "UV");
        lv_obj_set_style_bg_color(H.uv_dot, lv_color_hex(wx ? UI_RAMP_SUN[ui_wx_uv_band(uv)] : UI_RGB_OFF), 0);
        snprintf(b, sizeof(b), "%d %s", (int)lroundf(uv), ui_wx_uv_name(uv));
        lv_label_set_text(H.press_txt, b);
        lv_obj_set_hidden(H.press_arrow, true);
        ui_dim(H.m_col[3], !wx);
    } else {
        lv_label_set_text(H.m4_key, "Pressure");
        ok = pick(s, M_OUT_PRESS, w->now.pressure > 0 ? w->now.pressure : NAN, wx, &v);
        metric_fmt(M_OUT_PRESS, v, b, sizeof(b));
        lv_label_set_text(H.press_txt, b);
        /* the 3 h trend only from the station's own history */
        float dp = ui_live(s, M_OUT_PRESS) && s->st_press.ok ? lv->v[M_OUT_PRESS] - s->st_press.ago_3h : NAN;
        lv_obj_set_hidden(H.press_arrow, !isfinite(dp));
        if (isfinite(dp)) lv_image_set_rotation(H.press_arrow, dp > 1 ? 0 : dp < -1 ? 1800 : 900);
        ui_dim(H.m_col[3], !ok);
    }

    update_bedroom(s);
    ui_life_set(ui_wx_mood(w, lv, s->theme), s->theme, lv->ok[M_OUT_WIND] ? lv->v[M_OUT_WIND] : w->now.wind_kmh,
                lv->ok[M_OUT_WDIR] ? lv->v[M_OUT_WDIR] : 0, ui_wx_sun_frac(w, s->now));
    /* what it wears: a mask when the outdoor air is poor, shades in a very high UV */
    ui_life_set_wear(!air.stale && air.tier >= 3, wx && uv_ok && ui_wx_uv_band(w->now.uv) >= 3 && day);

    /* days */
    for (int i = 0; i < NDAYS; i++) {
        bool ok = i < s->n_days;
        lv_obj_set_hidden(H.day[i].card, !ok && w->ok);
        lv_obj_set_hidden(H.day[i].pop, !ok);
        lv_obj_set_hidden(H.day[i].drop, !ok);
        if (!ok) {                                  /* no forecast yet: five "?" cards */
            ui_day_label(s->now, i, b, sizeof(b));
            lv_label_set_text(H.day[i].name, b);
            lv_image_set_src(H.day[i].icon, WX60[UI_WX_UNKNOWN]);
            lv_label_set_text(H.day[i].hi, "--");
            lv_label_set_text(H.day[i].lo, "");
            continue;
        }
        const ui_day_t *d = &s->days[i];
        lv_label_set_text(H.day[i].name, d->name);
        bool wet = d->pop >= 30;
        snprintf(b, sizeof(b), "%u%%", d->pop);
        lv_label_set_text(H.day[i].pop, b);
        lv_obj_set_style_text_color(H.day[i].pop, lv_color_hex(wet ? UI_RAIN : UI_WHITE), 0);
        lv_obj_set_style_text_opa(H.day[i].pop, wet ? LV_OPA_COVER : UI_OPA_T3, 0);
        lv_obj_set_style_image_recolor(H.day[i].drop, lv_color_hex(wet ? UI_RAIN : UI_WHITE), 0);
        lv_obj_set_style_image_recolor_opa(H.day[i].drop, LV_OPA_COVER, 0);
        lv_obj_set_style_image_opa(H.day[i].drop, wet ? LV_OPA_COVER : UI_OPA_T3, 0);
        lv_image_set_src(H.day[i].icon, WX60[d->icon]);
        snprintf(b, sizeof(b), "%d\xC2\xB0", d->hi);
        lv_label_set_text(H.day[i].hi, b);
        snprintf(b, sizeof(b), "%d\xC2\xB0", d->lo);
        lv_label_set_text(H.day[i].lo, b);
    }

    /* next 24 hours: now + the hours, labelled every 3 hours; the next sunset and sunrise, the sooner first */
    time_t nr, ns;
    ui_sun_next(w, s->now, &nr, &ns);
    if (!w->ok) nr = ns = 0;
    ui_fmt_hm(ns, t, sizeof(t));
    lv_label_set_text(H.sunset, t);
    ui_fmt_hm(nr, t, sizeof(t));
    lv_label_set_text(H.sunrise, t);
    lv_obj_move_to_index(lv_obj_get_parent(H.sunrise), nr && ns && nr < ns ? 0 : 1);
    chart24_slot_t cs[CHART24_MAX];
    int n;
    n = ui_slots(s, SLOTS_TEMP, false, 0, cs, CHART24_MAX);
    ui_chart24_set(H.chart, cs, n);

    update_tips(s);
}

/* the sky was drawn again (theme): paint the Current-weather card's backdrop again */

