/*
 * ui_settings.c  -  Settings page
 */
#include "ui_env.h"
#include "ui_priv.h"
#include "ui_comp.h"
#include "ui_theme.h"
#include "platform_hooks.h"
#include "tz_table.h"
#include "ui_update.h"
#include "esp_app_desc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIST_X 32
#define LIST_W 300
#define PANEL_X (LIST_X + LIST_W + 16)
#define PANEL_W (UI_W - 32 - PANEL_X)
#define CARD_Y 96
#define CARD_H (UI_H - 32 - CARD_Y)
#define OPA_CARD 18                     /* the data screens' quieter glass */
#define NAVY_TXT 0x1B2A4A
#define ROW_H 100
#define UNIT_ROW_H 86                   /* Units has six rows */
#define PAD 36                          /* panel padding */
#define TITLE_W 330                     /* the left column of a row: title + hint */

typedef enum { S_DISPLAY, S_NIGHT, S_WIFI, S_LOC, S_WEEK, S_DB, S_UNITS, S_SYSTEM, S_ABOUT, S_COUNT } sect_t;   /* = ui_set_sect_t */

static const struct { const char *name; const lv_image_dsc_t *icon; const char *sub; } SECT[S_COUNT] = {
    [S_DISPLAY] = {"Display", &img_li_sun_22, "Brightness and when the screen dims"},
    [S_NIGHT]   = {"Night clock", &img_li_moon_22, "The clock for the night, in amber or red"},
    [S_WIFI]    = {"Wi-Fi", &img_li_wifi_22, "The network the display uses"},
    [S_LOC]     = {"Location", &img_li_pin_22, "Where the forecast is for"},
    [S_WEEK]    = {"Your week", &img_li_calendar_22, "Work days, commute and laundry: the tips on Home follow them"},
    [S_DB]      = {"Database", &img_li_db_22, "Where the readings come from"},
    [S_UNITS]   = {"Units", &img_li_ruler_22, "How readings and the time are shown"},
    [S_SYSTEM]  = {"System", &img_li_power_22, "Restart, factory reset"},
    [S_ABOUT]   = {"About", &img_li_info_22, "Firmware, network and hardware"},
};

static struct {
    sect_t sel;
    lv_obj_t *item[S_COUNT], *item_icon[S_COUNT], *item_txt[S_COUNT];
    lv_obj_t *page[S_COUNT], *panel;
    /* display */
    lv_obj_t *bright, *bright_v, *dim_sw, *dim, *dim_v, *off_seg[4], *off_txt[4];
    /* night clock */
    lv_obj_t *auto_sw, *from_v, *to_v, *win_hint, *tone_card[2];
    /* your week */
    lv_obj_t *wd_btn[7], *wd_txt[7], *wk_v[4];
    const ui_state_t *st;               /* the latest state (ui.c's, lives on) */
} S;

static const uint16_t OFF_S[4] = {0, 300, 900, 3600};
static const char *const OFF_KEY[4] = {"Never", "5 min", "15 min", "1 hour"};

/* ---------------------------------------------------------------- config */
static display_cfg_t cfg(void)
{
    display_cfg_t c;
    display_cfg_load(&c);
    return c;
}

/* ---------------------------------------------------------------- widgets */
static void style_slider(lv_obj_t *sl)
{
    lv_obj_set_height(sl, 8);
    lv_obj_set_style_bg_color(sl, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sl, 46, LV_PART_MAIN);
    lv_obj_set_style_radius(sl, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sl, lv_color_white(), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(sl, 4, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(sl, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_pad_all(sl, 10, LV_PART_KNOB);           /* a 28 px knob */
    lv_obj_set_style_shadow_width(sl, 12, LV_PART_KNOB);
    lv_obj_set_style_shadow_opa(sl, 90, LV_PART_KNOB);
    lv_obj_set_ext_click_area(sl, 16);
    lv_obj_set_style_outline_width(sl, 0, LV_STATE_FOCUS_KEY);   /* the sim's keyboard group */
}

static void style_switch(lv_obj_t *sw)
{
    lv_obj_set_size(sw, 66, 38);
    lv_obj_set_style_bg_color(sw, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sw, 56, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, lv_color_hex(UI_GOOD), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_pad_all(sw, -4, LV_PART_KNOB);
    lv_obj_set_ext_click_area(sw, 12);
    lv_obj_set_style_outline_width(sw, 0, LV_STATE_FOCUS_KEY);
}

/* a value read-out right of a slider */
static lv_obj_t *value_label(lv_obj_t *parent)
{
    lv_obj_t *v = ui_label(parent, "", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_width(v, 76);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
    return v;
}

/* a settings row: title + hint on the left; returns the control area on the right */
static int32_t row_h = ROW_H;
static lv_obj_t *row(lv_obj_t *page, int i, const char *title, const char *hint, lv_obj_t **hint_out)
{
    const int32_t y = 108 + i * row_h;
    if (i > 0) {
        lv_obj_t *hr = ui_card(page, PAD, y - 1, PANEL_W - 2 * PAD, 1, 38, 0);
        lv_obj_set_style_bg_color(hr, lv_color_white(), 0);
    }
    lv_obj_t *l = ui_col(page, 4, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(l, PAD, y + (row_h == ROW_H ? 20 : (row_h - 52) / 2));
    lv_obj_t *t = ui_label(l, title, UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    (void)t;
    lv_obj_t *h = ui_label(l, hint, UI_W500, 17, UI_WHITE, UI_OPA_T2);
    lv_obj_set_width(h, TITLE_W);
    lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
    if (hint_out) *hint_out = h;
    lv_obj_t *c = ui_row(page, 16, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(c, row_h);
    lv_obj_align(c, LV_ALIGN_TOP_RIGHT, -PAD, y);
    return c;
}

/* segmented control */
/* the callback gets base + the index as user data */
static lv_obj_t *seg(lv_obj_t *parent, const char *const *keys, int n, lv_obj_t **btn, lv_obj_t **txt, lv_event_cb_t cb, int base)
{
    lv_obj_t *g = ui_row(parent, 4, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(g, 5, 0);
    lv_obj_set_style_radius(g, 26, 0);
    lv_obj_set_style_bg_color(g, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(g, 26, 0);
    for (int i = 0; i < n; i++) {
        btn[i] = ui_row(g, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(btn[i], 20, 0);
        lv_obj_set_style_pad_ver(btn[i], 10, 0);
        lv_obj_set_style_radius(btn[i], 21, 0);
        lv_obj_set_style_bg_color(btn[i], lv_color_white(), 0);
        txt[i] = ui_label(btn[i], keys[i], UI_W600, 19, UI_WHITE, UI_OPA_T2);
        ui_tap(btn[i], cb, (void *)(intptr_t)(base + i));
    }
    return g;
}
static void seg_set(lv_obj_t **btn, lv_obj_t **txt, int n, int on)
{
    for (int i = 0; i < n; i++) {
        lv_obj_set_style_bg_opa(btn[i], i == on ? UI_OPA_PILL : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(txt[i], lv_color_hex(i == on ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(txt[i], i == on ? LV_OPA_COVER : UI_OPA_T2, 0);
    }
}

/* [-] 22:00 [+] */
static lv_obj_t *round_btn(lv_obj_t *parent, const char *sym, lv_event_cb_t cb, intptr_t user)
{   /* sym NULL: a minus, drawn (U+2212 is not in the font and "-" is too short) */
    lv_obj_t *b = ui_row(parent, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(b, 46, 46);
    lv_obj_set_style_radius(b, 23, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, 30, 0);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (sym) ui_label(b, sym, UI_W600, 26, UI_WHITE, LV_OPA_COVER);
    else {
        lv_obj_t *m = ui_card(b, 0, 0, 14, 2, LV_OPA_COVER, 1);
        lv_obj_set_style_bg_color(m, lv_color_white(), 0);
    }
    lv_obj_set_ext_click_area(b, 8);
    ui_tap(b, cb, (void *)user);
    return b;
}
static lv_obj_t *stepper(lv_obj_t *parent, const char *key, lv_event_cb_t cb, int which)
{
    lv_obj_t *g = ui_row(parent, 10, LV_FLEX_ALIGN_CENTER);
    ui_label(g, key, UI_W500, 18, UI_WHITE, UI_OPA_T2);
    round_btn(g, NULL, cb, which * 2);
    lv_obj_t *v = ui_label(g, "", UI_W600, 24, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_width(v, 78);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0);
    round_btn(g, "+", cb, which * 2 + 1);
    return v;
}

/* ---------------------------------------------------------------- display */
static void display_show(void)
{
    const display_cfg_t c = cfg();
    lv_slider_set_value(S.bright, c.brightness, LV_ANIM_OFF);
    lv_label_set_text_fmt(S.bright_v, "%d %%", c.brightness);
    lv_obj_set_state(S.dim_sw, LV_STATE_CHECKED, c.auto_dim);
    lv_slider_set_value(S.dim, c.dim_brightness, LV_ANIM_OFF);
    lv_label_set_text_fmt(S.dim_v, "%d %%", c.dim_brightness);
    int k = 0;
    for (int i = 0; i < 4; i++) if (OFF_S[i] == c.timeout_s) k = i;
    seg_set(S.off_seg, S.off_txt, 4, k);
}

static void on_bright(lv_event_t *e)
{
    display_cfg_t c = cfg();
    c.brightness = (uint8_t)lv_slider_get_value(S.bright);
    lv_label_set_text_fmt(S.bright_v, "%d %%", c.brightness);
    display_set_backlight(c.brightness);                     /* as you drag */
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) display_cfg_save(&c);
}
static void on_dim(lv_event_t *e)
{
    display_cfg_t c = cfg();
    c.dim_brightness = (uint8_t)lv_slider_get_value(S.dim);
    lv_label_set_text_fmt(S.dim_v, "%d %%", c.dim_brightness);
    display_set_backlight(c.dim_brightness);                 /* a preview while the finger is down */
    if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
        display_set_backlight(c.brightness);
        display_cfg_save(&c);
    }
}
static void on_dim_sw(lv_event_t *e)
{
    (void)e;
    display_cfg_t c = cfg();
    c.auto_dim = lv_obj_has_state(S.dim_sw, LV_STATE_CHECKED);
    display_cfg_save(&c);
}
static void on_off(lv_event_t *e)
{
    display_cfg_t c = cfg();
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    c.timeout_s = OFF_S[i];
    display_cfg_save(&c);
    seg_set(S.off_seg, S.off_txt, 4, i);
}

static void build_display(lv_obj_t *p)
{
    lv_obj_t *c = row(p, 0, "Brightness", "During the day", NULL);
    S.bright = lv_slider_create(c);
    lv_obj_set_width(S.bright, 340);
    lv_slider_set_range(S.bright, 5, 100);
    style_slider(S.bright);
    lv_obj_add_event_cb(S.bright, on_bright, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(S.bright, on_bright, LV_EVENT_RELEASED, NULL);
    S.bright_v = value_label(c);

    c = row(p, 1, "Dim at night", "Lower the brightness in the night window", NULL);
    S.dim_sw = lv_switch_create(c);
    style_switch(S.dim_sw);
    lv_obj_add_event_cb(S.dim_sw, on_dim_sw, LV_EVENT_VALUE_CHANGED, NULL);

    c = row(p, 2, "Night brightness", "When dimmed, and under the night clock", NULL);
    S.dim = lv_slider_create(c);
    lv_obj_set_width(S.dim, 340);
    lv_slider_set_range(S.dim, 1, 50);
    style_slider(S.dim);
    lv_obj_add_event_cb(S.dim, on_dim, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(S.dim, on_dim, LV_EVENT_RELEASED, NULL);
    S.dim_v = value_label(c);

    c = row(p, 3, "Screen off", "After this long without a touch", NULL);
    seg(c, OFF_KEY, 4, S.off_seg, S.off_txt, on_off, 0);
}

/* ---------------------------------------------------------------- night clock */
static const uint32_t TONE_RGB[2] = {0xFFA23A, 0xFF3B2F};

static void night_show_cfg(void)
{
    const display_cfg_t c = cfg();
    lv_obj_set_state(S.auto_sw, LV_STATE_CHECKED, c.night_clock);
    char h[12];
    ui_fmt_hour(c.night_start_h, h, sizeof(h));
    lv_label_set_text(S.from_v, h);
    ui_fmt_hour(c.night_end_h, h, sizeof(h));
    lv_label_set_text(S.to_v, h);
    int hours = (c.night_end_h - c.night_start_h + 24) % 24;
    if (hours) lv_label_set_text_fmt(S.win_hint, "%d hours, every night", hours);
    else lv_label_set_text(S.win_hint, "Start and end are the same: no night window");
    for (int i = 0; i < 2; i++) {
        const bool on = c.night_tone == i;
        lv_obj_set_style_border_width(S.tone_card[i], on ? 3 : 1, 0);
        lv_obj_set_style_border_opa(S.tone_card[i], on ? LV_OPA_COVER : 60, 0);
    }
}

static void on_auto(lv_event_t *e)
{
    (void)e;
    display_cfg_t c = cfg();
    c.night_clock = lv_obj_has_state(S.auto_sw, LV_STATE_CHECKED);
    display_cfg_save(&c);
}
static void on_hour(lv_event_t *e)
{
    const int k = (int)(intptr_t)lv_event_get_user_data(e), which = k / 2, d = k % 2 ? 1 : -1;
    display_cfg_t c = cfg();
    uint8_t *h = which ? &c.night_end_h : &c.night_start_h;
    *h = (uint8_t)((*h + d + 24) % 24);
    display_cfg_save(&c);
    night_show_cfg();
}
static void on_tone(lv_event_t *e)
{
    display_cfg_t c = cfg();
    c.night_tone = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    display_cfg_save(&c);
    night_show_cfg();
}
static void on_show_now(lv_event_t *e) { (void)e; ui_night_now(); }

static void build_night(lv_obj_t *p)
{
    lv_obj_t *c = row(p, 0, "Automatic", "Comes up in the night window once the screen is left alone for a minute", NULL);
    S.auto_sw = lv_switch_create(c);
    style_switch(S.auto_sw);
    lv_obj_add_event_cb(S.auto_sw, on_auto, LV_EVENT_VALUE_CHANGED, NULL);

    c = row(p, 1, "Night window", "", &S.win_hint);
    lv_obj_set_style_pad_column(c, 30, 0);
    S.from_v = stepper(c, "From", on_hour, 0);
    S.to_v = stepper(c, "Until", on_hour, 1);

    /* colour: a small preview of each tone */
    c = row(p, 2, "Colour", "No blue light at night. Red is the dimmest", NULL);
    lv_obj_set_height(c, ROW_H + 40);
    lv_obj_set_style_pad_column(c, 18, 0);
    static const char *const TN[2] = {"Amber", "Red"};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *t = ui_col(c, 2, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(t, 170, 112);
        lv_obj_set_style_bg_color(t, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(t, 18, 0);
        lv_obj_set_style_border_color(t, lv_color_white(), 0);
        lv_obj_set_flex_align(t, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ui_label(t, "23:42", UI_W500, 44, TONE_RGB[i], 235);
        ui_label(t, TN[i], UI_W600, 16, TONE_RGB[i], 150);
        ui_tap(t, on_tone, (void *)(intptr_t)i);
        S.tone_card[i] = t;
    }

    /* show now */
    lv_obj_t *b = ui_row(p, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(b, 52);
    lv_obj_set_style_pad_hor(b, 24, 0);
    lv_obj_set_style_radius(b, 26, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, UI_OPA_PILL, 0);
    ui_icon(b, &img_li_moon_22, NAVY_TXT, LV_OPA_COVER);
    ui_label(b, "Show the night clock", UI_W600, 20, NAVY_TXT, LV_OPA_COVER);
    lv_obj_set_pos(b, PAD, 108 + 3 * ROW_H + 64);
    ui_tap(b, on_show_now, NULL);
    lv_obj_t *h = ui_label(p, "Or swipe up from the bar at the bottom of the screen, any time. A tap wakes the screen.",
                           UI_W500, 17, UI_WHITE, UI_OPA_T2);
    lv_obj_set_width(h, PANEL_W - 2 * PAD - 300);
    lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(h, PAD + 300, 108 + 3 * ROW_H + 64 + 4);
}

/* ---------------------------------------------------------------- your week
 * work days and four times in 15-minute steps, saved at once (week_cfg_save) */
#define WK_STEP 15
static const int WD_ORDER[7] = {1, 2, 3, 4, 5, 6, 0};          /* tm_wday, Monday first */

static void fmt_min(int m, char *b, size_t n)
{
    ui_fmt_hm(ui_day_start(platform_time(), 0) + m * 60, b, n);   /* the clock's 12 / 24 h */
}

static void week_show(void)
{
    week_cfg_t c;
    week_cfg_load(&c);
    for (int i = 0; i < 7; i++) {
        const bool on = (c.work_days >> WD_ORDER[i]) & 1;
        lv_obj_set_style_bg_opa(S.wd_btn[i], on ? UI_OPA_PILL : 30, 0);
        lv_obj_set_style_text_color(S.wd_txt[i], lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(S.wd_txt[i], on ? LV_OPA_COVER : UI_OPA_T2, 0);
    }
    const uint16_t v[4] = {c.leave_min, c.home_min, c.laundry_from_min, c.laundry_to_min};
    char b[16];
    for (int i = 0; i < 4; i++) { fmt_min(v[i], b, sizeof(b)); lv_label_set_text(S.wk_v[i], b); }
}

static void on_wday(lv_event_t *e)
{
    week_cfg_t c;
    week_cfg_load(&c);
    c.work_days ^= (uint8_t)(1u << WD_ORDER[(int)(intptr_t)lv_event_get_user_data(e)]);
    week_cfg_save(&c);
    week_show();
    ui_reload();
}

/* steppers keep the order: leave before home, laundry out before in */
static void on_wk_time(lv_event_t *e)
{
    const int k = (int)(intptr_t)lv_event_get_user_data(e), which = k / 2, d = k % 2 ? WK_STEP : -WK_STEP;
    week_cfg_t c;
    week_cfg_load(&c);
    uint16_t *v[4] = {&c.leave_min, &c.home_min, &c.laundry_from_min, &c.laundry_to_min};
    const int lo = which % 2 ? *v[which - 1] + WK_STEP : 0, hi = which % 2 ? 24 * 60 - WK_STEP : *v[which + 1] - WK_STEP;
    int m = *v[which] + d;
    if (m < lo || m > hi) return;
    *v[which] = (uint16_t)m;
    week_cfg_save(&c);
    week_show();
    ui_reload();
}

static void build_week(lv_obj_t *p)
{
    lv_obj_t *c = row(p, 0, "Work days", "The days you go to work; the others are days off", NULL);
    lv_obj_set_style_pad_column(c, 8, 0);
    static const char *const WD[7] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
    for (int i = 0; i < 7; i++) {
        lv_obj_t *b = ui_row(c, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(b, 50, 50);
        lv_obj_set_style_radius(b, 25, 0);
        lv_obj_set_style_bg_color(b, lv_color_white(), 0);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        S.wd_txt[i] = ui_label(b, WD[i], UI_W600, 18, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_ext_click_area(b, 4);
        ui_tap(b, on_wday, (void *)(intptr_t)i);
        S.wd_btn[i] = b;
    }
    static const char *const T[4][2] = {
        {"Leave for work", "The way there: rain, cold, air and sun"},
        {"Home again", "The way back. From then on, Home plans the next day"},
        {"Laundry goes out", "Hung outside, on days off"},
        {"Laundry comes in", "Rain before then: Home says when to bring it in"},
    };
    for (int i = 0; i < 4; i++) {
        c = row(p, 1 + i, T[i][0], T[i][1], NULL);
        S.wk_v[i] = stepper(c, "", on_wk_time, i);
        lv_obj_set_width(S.wk_v[i], 124);                             /* "08:30 AM" */
    }
}

/* ---------------------------------------------------------------- system
 * restart (tap twice), factory reset (sheet); the system screen is up before the chip resets */
#define ARM_MS 4000
#define HANDOVER_MS 400
static struct { lv_obj_t *rs_btn, *rs_txt, *sheet; bool armed; } SY;

static lv_obj_t *button(lv_obj_t *parent, const char *text, uint32_t bg, lv_opa_t opa, uint32_t fg, lv_obj_t **txt)
{
    lv_obj_t *b = ui_row(parent, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(b, 52);
    lv_obj_set_style_pad_hor(b, 26, 0);
    lv_obj_set_style_radius(b, 26, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(b, opa, 0);
    lv_obj_set_ext_click_area(b, 8);
    lv_obj_t *l = ui_label(b, text, UI_W600, 20, fg, LV_OPA_COVER);
    if (txt) *txt = l;
    return b;
}

static void rs_arm(bool on)
{
    SY.armed = on;
    lv_label_set_text(SY.rs_txt, on ? "Tap again to restart" : "Restart");
    lv_obj_set_style_bg_color(SY.rs_btn, lv_color_hex(on ? UI_WARN : 0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(SY.rs_btn, on ? LV_OPA_COVER : 34, 0);
    lv_obj_set_style_text_color(SY.rs_txt, lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
}
static void rs_disarm(lv_timer_t *t) { (void)t; if (SY.armed) rs_arm(false); }
static void do_restart(lv_timer_t *t) { (void)t; platform_restart(); }
static void do_reset(lv_timer_t *t) { (void)t; platform_factory_reset(); }

static void on_restart(lv_event_t *e)
{
    (void)e;
    if (!SY.armed) {
        rs_arm(true);
        lv_timer_set_repeat_count(lv_timer_create(rs_disarm, ARM_MS, NULL), 1);
        return;
    }
    rs_arm(false);
    ui_update_busy("Restarting", "Helia will be back in a moment.");
    lv_timer_set_repeat_count(lv_timer_create(do_restart, HANDOVER_MS, NULL), 1);
}

static void on_reset_cancel(lv_event_t *e) { (void)e; lv_obj_set_hidden(SY.sheet, true); }
static void on_reset_go(lv_event_t *e)
{
    (void)e;
    lv_obj_set_hidden(SY.sheet, true);
    ui_update_busy("Erasing", "Helia is forgetting its settings, then starts the setup again.");
    lv_timer_set_repeat_count(lv_timer_create(do_reset, HANDOVER_MS, NULL), 1);
}

static void reset_sheet(void)
{
    if (SY.sheet) { lv_obj_set_hidden(SY.sheet, false); lv_obj_move_foreground(SY.sheet); return; }
    SY.sheet = ui_box(lv_screen_active(), 0, 0, UI_W, UI_H);
    lv_obj_set_style_bg_color(SY.sheet, lv_color_hex(0x0B1430), 0);
    lv_obj_set_style_bg_opa(SY.sheet, LV_OPA_COVER, 0);      /* opaque: the page under it is not drawn */
    lv_obj_set_clickable(SY.sheet, true);                         /* nothing underneath */
    const int32_t w = 640, h = 340;
    lv_obj_t *c = ui_card(SY.sheet, (UI_W - w) / 2, (UI_H - h) / 2, w, h, LV_OPA_COVER, UI_RADIUS);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x202A46), 0);
    lv_obj_t *t = ui_label(c, "Erase everything?", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, 40, 36);
    t = ui_label(c, "Helia forgets the Wi-Fi network, the token, the place, your week and every setting, "
                    "then starts the setup again. The readings in your database stay where they are.",
                 UI_W500, 19, UI_WHITE, UI_OPA_T2);
    lv_obj_set_width(t, w - 80);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_line_space(t, 4, 0);
    lv_obj_set_pos(t, 40, 92);
    lv_obj_t *r = ui_row(c, 14, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(r, LV_ALIGN_BOTTOM_RIGHT, -32, -32);
    ui_tap(button(r, "Cancel", 0xFFFFFF, 34, UI_WHITE, NULL), on_reset_cancel, NULL);
    ui_tap(button(r, "Erase and restart", UI_BAD, LV_OPA_COVER, NAVY_TXT, NULL), on_reset_go, NULL);
}
static void on_reset(lv_event_t *e) { (void)e; reset_sheet(); }

static void build_system(lv_obj_t *p)
{
    lv_obj_t *c = row(p, 0, "Restart", "Turns Helia off and on again. Everything you set stays.", NULL);
    SY.rs_btn = button(c, "Restart", 0xFFFFFF, 34, UI_WHITE, &SY.rs_txt);
    ui_tap(SY.rs_btn, on_restart, NULL);

    c = row(p, 1, "Factory reset", "Erases Wi-Fi, the token, the place and every setting, then starts the setup again", NULL);
    ui_tap(button(c, "Factory reset", 0xFFFFFF, 34, UI_BAD, NULL), on_reset, NULL);

    c = row(p, 2, "Firmware", "Updates install by themselves and show their progress on the screen", NULL);
    ui_label(c, esp_app_get_description()->version, UI_W600, 22, UI_WHITE, LV_OPA_COVER);
}

/* ---------------------------------------------------------------- units
 * values stay in base units; only what is shown changes (units.h) */
typedef enum { UR_TEMP, UR_WIND, UR_PRESS, UR_RAIN, UR_CLOCK, UR_COUNT } urow_t;
#define U_MAXK 4
static const struct { const char *title; int n; const char *key[U_MAXK]; } UROW[UR_COUNT] = {
    [UR_TEMP]  = {"Temperature", 2, {"\xC2\xB0""C", "\xC2\xB0""F"}},
    [UR_WIND]  = {"Wind speed", 4, {"km/h", "m/s", "mph", "knots"}},
    [UR_PRESS] = {"Pressure", 3, {"hPa", "mmHg", "inHg"}},
    [UR_RAIN]  = {"Rain", 2, {"mm", "inches"}},
    [UR_CLOCK] = {"Clock", 2, {"24-hour", "12-hour"}},
};
static struct {
    lv_obj_t *btn[UR_COUNT][U_MAXK], *txt[UR_COUNT][U_MAXK], *hint[UR_COUNT];
    lv_obj_t *tz_hint, *tz_city;
} UN;

static int unit_of(const units_cfg_t *u, urow_t r)
{
    switch (r) {
    case UR_TEMP: return u->temp;
    case UR_WIND: return u->wind;
    case UR_PRESS: return u->press;
    case UR_RAIN: return u->rain;
    default: return u->clock_12h;
    }
}

static void units_show(void)
{
    const units_cfg_t *u = units_get();
    for (int r = 0; r < UR_COUNT; r++) seg_set(UN.btn[r], UN.txt[r], UROW[r].n, unit_of(u, (urow_t)r));
    /* hints: a reading now, in the chosen unit */
    const ui_state_t *st = S.st;
    char b[64], v[24];
    const bool t = st && ui_live(st, M_OUT_TEMP), w = st && ui_live(st, M_OUT_WIND), pr = st && ui_live(st, M_OUT_PRESS);
    if (t) { metric_fmt(M_OUT_TEMP, st->live.v[M_OUT_TEMP], v, sizeof(v)); snprintf(b, sizeof(b), "Outside now: %s %s", v, u_temp_unit()); }
    lv_label_set_text(UN.hint[UR_TEMP], t ? b : "Outside, bedroom, feels like, dew point");
    if (w) { metric_fmt(M_OUT_WIND, st->live.v[M_OUT_WIND], v, sizeof(v)); snprintf(b, sizeof(b), "Wind now: %s %s", v, u_wind_unit()); }
    lv_label_set_text(UN.hint[UR_WIND], w ? b : "Wind and gusts");
    if (pr) { metric_fmt(M_OUT_PRESS, st->live.v[M_OUT_PRESS], v, sizeof(v)); snprintf(b, sizeof(b), "Pressure now: %s %s", v, u_press_unit()); }
    lv_label_set_text(UN.hint[UR_PRESS], pr ? b : "Air pressure");
    snprintf(b, sizeof(b), "Light rain is about %.*f %s an hour", u_rain_dec(), (double)u_rain(1), u_rain_unit());
    lv_label_set_text(UN.hint[UR_RAIN], b);
    ui_fmt_hm(platform_time(), v, sizeof(v));
    snprintf(b, sizeof(b), "Now: %s", v);
    lv_label_set_text(UN.hint[UR_CLOCK], b);

    /* the zone in use: the city on the button, country and offset (summer time said) below */
    char id[40];
    tz_cfg_load(id, sizeof(id));
    const tz_zone_t *z = tz_find(id);
    if (z) {
        bool dst;
        tz_fmt_offset(tz_offset_at(z->posix, platform_time(), &dst), v, sizeof(v));
        snprintf(b, sizeof(b), "%s \xC2\xB7 %s%s", z->country, v, dst ? ", summer time" : "");
    }
    lv_label_set_text(UN.tz_city, z ? z->city : "Choose");
    lv_label_set_text(UN.tz_hint, z ? b : "Not set");
}

static void on_unit(lv_event_t *e)
{
    const int k = (int)(intptr_t)lv_event_get_user_data(e), r = k / U_MAXK, i = k % U_MAXK;
    units_cfg_t u = *units_get();
    switch ((urow_t)r) {
    case UR_TEMP: u.temp = (uint8_t)i; break;
    case UR_WIND: u.wind = (uint8_t)i; break;
    case UR_PRESS: u.press = (uint8_t)i; break;
    case UR_RAIN: u.rain = (uint8_t)i; break;
    default: u.clock_12h = i == 1; break;
    }
    units_set(&u);
    units_cfg_save(&u);
    ui_units_changed();                                 /* every page shown again */
    units_show();
}

static void tz_changed(void)
{
    ui_units_changed();                                 /* every clock and time again */
    units_show();
}
static void on_tz(lv_event_t *e) { ui_tz_open(lv_event_get_target_obj(e), tz_changed); }

static void build_units(lv_obj_t *p)
{
    row_h = UNIT_ROW_H;
    for (int r = 0; r < UR_COUNT; r++) {
        lv_obj_t *c = row(p, r, UROW[r].title, "", &UN.hint[r]);
        seg(c, UROW[r].key, UROW[r].n, UN.btn[r], UN.txt[r], on_unit, r * U_MAXK);
    }
    /* time zone: the chosen city on a button that opens the picker */
    lv_obj_t *c = row(p, UR_COUNT, "Time zone", "", &UN.tz_hint);
    lv_obj_t *b = ui_row(c, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(b, 52);
    lv_obj_set_style_pad_left(b, 24, 0);
    lv_obj_set_style_pad_right(b, 16, 0);
    lv_obj_set_style_radius(b, 26, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, 34, 0);
    lv_obj_set_ext_click_area(b, 8);
    UN.tz_city = ui_label(b, "", UI_W600, 20, UI_WHITE, LV_OPA_COVER);
    ui_icon(b, &img_li_chev_22, UI_WHITE, LV_OPA_COVER);
    ui_tap(b, on_tz, NULL);
    row_h = ROW_H;
}

/* ---------------------------------------------------------------- location */
static void loc_changed(void) { ui_reload(); }          /* the forecast for the new place, every page */

/* ---------------------------------------------------------------- list */
static void sect_select(sect_t s)
{
    S.sel = s;
    for (int i = 0; i < S_COUNT; i++) {
        const bool on = i == (int)s;
        lv_obj_set_style_bg_opa(S.item[i], on ? UI_OPA_PILL : LV_OPA_TRANSP, 0);
        lv_obj_set_style_image_recolor(S.item_icon[i], lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_color(S.item_txt[i], lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_hidden(S.page[i], !on);
    }
    if (s == S_DISPLAY) display_show();
    if (s == S_NIGHT) night_show_cfg();
    if (s == S_WIFI) ui_wifi_shown();
    if (s == S_LOC) ui_loc_update();
    if (s == S_WEEK) week_show();
    if (s == S_DB) ui_db_update(S.st);
    if (s == S_UNITS) units_show();
    if (s == S_ABOUT) ui_about_update(S.st);
}

void ui_settings_section(ui_set_sect_t s)
{
    if (s >= SET_COUNT) return;
    sect_select((sect_t)s);
}

/* the setup flow shows the Wi-Fi section as its own step (same panel size), then returns it */
lv_obj_t *ui_settings_borrow(ui_set_sect_t s)
{
    lv_obj_t *p = S.page[s];
    if (s == SET_WIFI) ui_wifi_shown();                          /* its first scan */
    if (s == SET_LOC) ui_loc_update();
    lv_obj_set_hidden(p, false);
    return p;
}
void ui_settings_return(ui_set_sect_t s)
{
    lv_obj_set_parent(S.page[s], S.panel);
    lv_obj_set_pos(S.page[s], 0, 0);
    sect_select(S.sel);
}
static void on_item(lv_event_t *e) { sect_select((sect_t)(intptr_t)lv_event_get_user_data(e)); }

void ui_settings_create(lv_obj_t *tile)
{
    lv_obj_t *bg = lv_image_create(tile);                    /* the data screens' navy: sharp text */
    lv_obj_set_pos(bg, 0, 0);
    lv_image_set_src(bg, ui_data_bg());
    ui_cover(bg);                                            /* the sky under it is never drawn */
    ui_topbar(tile, &img_li_gear_24, "Settings", true);

    lv_obj_t *list = ui_card(tile, LIST_X, CARD_Y, LIST_W, CARD_H, OPA_CARD, UI_RADIUS);
    lv_obj_t *col = ui_col(list, 6, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, 14, 14);
    for (int i = 0; i < S_COUNT; i++) {
        lv_obj_t *it = ui_row(col, 14, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(it, LIST_W - 28, 60);
        lv_obj_set_style_pad_left(it, 20, 0);
        lv_obj_set_style_radius(it, 30, 0);
        lv_obj_set_style_bg_color(it, lv_color_white(), 0);
        S.item_icon[i] = ui_icon(it, SECT[i].icon, UI_WHITE, LV_OPA_COVER);
        S.item_txt[i] = ui_label(it, SECT[i].name, UI_W600, 20, UI_WHITE, LV_OPA_COVER);
        ui_tap(it, on_item, (void *)(intptr_t)i);
        S.item[i] = it;
    }

    lv_obj_t *panel = ui_card(tile, PANEL_X, CARD_Y, PANEL_W, CARD_H, OPA_CARD, UI_RADIUS);
    S.panel = panel;
    for (int i = 0; i < S_COUNT; i++) {
        lv_obj_t *p = ui_box(panel, 0, 0, PANEL_W, CARD_H);
        lv_obj_t *t = ui_label(p, SECT[i].name, UI_W600, 30, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_pos(t, PAD, 30);
        lv_obj_t *st = ui_label(p, SECT[i].sub, UI_W500, 18, UI_WHITE, UI_OPA_T2);
        lv_obj_set_pos(st, PAD, 72);
        S.page[i] = p;
        if (i == S_DISPLAY) build_display(p);
        else if (i == S_NIGHT) build_night(p);
        else if (i == S_WIFI) ui_wifi_build(p, PAD, PANEL_W, CARD_H);
        else if (i == S_LOC) ui_loc_build(p, PAD, PANEL_W, CARD_H, loc_changed);
        else if (i == S_WEEK) build_week(p);
        else if (i == S_DB) ui_db_build(p, PAD, PANEL_W, CARD_H);
        else if (i == S_UNITS) build_units(p);
        else if (i == S_SYSTEM) build_system(p);
        else ui_about_build(p, PAD, PANEL_W, CARD_H);
    }
    sect_select(S_DISPLAY);

    const char *d = ui_env("UI_SET");                         /* debug: UI_SET=0..8 opens that section */
    if (d && atoi(d) >= 0 && atoi(d) < S_COUNT) sect_select((sect_t)atoi(d));
}

void ui_settings_update(const ui_state_t *s)
{
    S.st = s;
    if (S.sel == S_DB) ui_db_update(s);
    else if (S.sel == S_UNITS) units_show();
    else if (S.sel == S_ABOUT) ui_about_update(s);
    else if (S.sel == S_DISPLAY) display_show();                  /* e.g. changed elsewhere */
    else if (S.sel == S_NIGHT) night_show_cfg();
    else if (S.sel == S_LOC) ui_loc_update();
    else if (S.sel == S_WEEK) week_show();                        /* the clock's 12 / 24 h */
}
