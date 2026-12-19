/*
 * ui_settings_loc.c  -  Settings > Location and search sheet
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "platform_hooks.h"
#include "tz_table.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NAVY_TXT 0x1B2A4A
#define KB_H 392                        /* the Wi-Fi password sheet's keyboard */
#define SHEET_W 880
#define SH_PAD 36
#define FIELD_Y 92
#define LIST_Y 196
#define RES_ROW_H 80
#define POLL_MS 100
#define SEARCH_TIMEOUT_MS 15000
#define QUERY_MAX 60

static struct {
    /* page */
    lv_obj_t *name, *line, *coord, *change_txt, *tz_icon, *tz_msg, *tz_btn, *tz_btn_txt;
    char tz_suggest[40];
    void (*page_changed)(void);
    /* sheet */
    lv_obj_t *sheet, *card, *ta, *go, *go_txt, *go_spin, *msg, *list, *kb;
    void (*changed)(void);
    lv_timer_t *poll;
    bool searching, typing;
    uint32_t search_t0;
    char query[QUERY_MAX + 4];
    location_t res[LOC_RESULTS_MAX];
    int n_res;
    /* the firmware task's answer, picked up by poll_cb */
    volatile bool answered;
    location_t ans[LOC_RESULTS_MAX];
    int n_ans;
} LC;

/* ---------------------------------------------------------------- text */
static void fmt_coord(double lat, double lon, char *b, size_t n)
{
    snprintf(b, n, "%.2f\xC2\xB0%c, %.2f\xC2\xB0%c", fabs(lat), lat >= 0 ? 'N' : 'S', fabs(lon), lon >= 0 ? 'E' : 'W');
}

/* "Greater London · England · United Kingdom", skipping what is empty */
static void fmt_where(const location_t *l, char *b, size_t n)
{
    const char *part[3] = {l->district, l->region, l->country};
    b[0] = 0;
    for (int i = 0; i < 3; i++) {
        if (!part[i][0]) continue;
        const size_t k = strlen(b);
        snprintf(b + k, n - k, "%s%s", k ? " \xC2\xB7 " : "", part[i]);
    }
}

/* "lat, lon" with optional N/S, E/W suffixes: "51.51, -0.13" / "51.51N 0.13W" */
static bool parse_coord(const char *s, double *lat, double *lon)
{
    double v[2];
    for (int i = 0; i < 2; i++) {
        while (*s == ' ' || *s == ',' || *s == ';') s++;
        char *e;
        v[i] = strtod(s, &e);
        if (e == s) return false;
        s = e;
        if (!strncmp(s, "\xC2\xB0", 2)) s += 2;
        while (*s == ' ') s++;
        const char c = (char)toupper((unsigned char)*s);
        if ((i == 0 && (c == 'N' || c == 'S')) || (i == 1 && (c == 'E' || c == 'W'))) {
            if (v[i] < 0) return false;
            if (c == 'S' || c == 'W') v[i] = -v[i];
            s++;
        }
    }
    while (*s == ' ') s++;
    if (*s) return false;
    if (!isfinite(v[0]) || !isfinite(v[1]) || fabs(v[0]) > 90 || fabs(v[1]) > 180) return false;
    *lat = v[0];
    *lon = v[1];
    return true;
}

static bool same_place(const location_t *a, const location_t *b)
{
    return fabs(a->lat - b->lat) < 0.005 && fabs(a->lon - b->lon) < 0.005;
}

/* ---------------------------------------------------------------- widgets */
static lv_obj_t *spinner(lv_obj_t *parent, int32_t size, uint32_t rgb)
{
    lv_obj_t *s = lv_spinner_create(parent);
    lv_obj_set_size(s, size, size);
    lv_obj_set_clickable(s, false);
    lv_spinner_set_anim_params(s, 900, 240);
    lv_obj_set_style_arc_width(s, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s, lv_color_hex(rgb), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s, 56, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s, lv_color_hex(rgb), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s, true, LV_PART_INDICATOR);
    return s;
}

static lv_obj_t *pill(lv_obj_t *parent, bool solid, const lv_image_dsc_t *icon, const char *text, lv_obj_t **txt)
{
    lv_obj_t *b = ui_row(parent, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(b, 52);
    lv_obj_set_style_pad_hor(b, 24, 0);
    lv_obj_set_style_radius(b, 26, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, solid ? UI_OPA_PILL : 34, 0);
    lv_obj_set_ext_click_area(b, 8);
    if (icon) ui_icon(b, icon, solid ? NAVY_TXT : UI_WHITE, LV_OPA_COVER);
    lv_obj_t *t = ui_label(b, text, UI_W600, 20, solid ? NAVY_TXT : UI_WHITE, LV_OPA_COVER);
    if (txt) *txt = t;
    return b;
}

static void hairline(lv_obj_t *p, int32_t x, int32_t y, int32_t w)
{
    lv_obj_t *l = ui_card(p, x, y, w, 1, 38, 0);
    lv_obj_set_style_bg_color(l, lv_color_white(), 0);
}

static lv_obj_t *wrap(lv_obj_t *p, const char *t, int32_t px, lv_opa_t opa, int32_t w)
{
    lv_obj_t *l = ui_label(p, t, UI_W500, px, UI_WHITE, opa);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

/* ---------------------------------------------------------------- the page */
void ui_loc_update(void)
{
    if (!LC.name) return;
    location_t l;
    char b[160], c[48];
    if (!location_cfg_load(&l)) {
        lv_label_set_text(LC.name, "No place yet");
        lv_label_set_text(LC.line, "Search for your town or village, so the forecast knows where you are.");
        lv_label_set_text(LC.coord, "");
        lv_label_set_text(LC.change_txt, "Choose");
        lv_obj_set_hidden(LC.tz_icon, true);
        lv_obj_set_hidden(LC.tz_btn, true);
        lv_label_set_text(LC.tz_msg, "Checked against your clock once a place is chosen.");
        lv_obj_set_style_text_color(LC.tz_msg, lv_color_white(), 0);
        lv_obj_set_style_text_opa(LC.tz_msg, UI_OPA_T2, 0);
        return;
    }
    fmt_coord(l.lat, l.lon, c, sizeof(c));
    lv_label_set_text(LC.name, l.name[0] ? l.name : c);
    fmt_where(&l, b, sizeof(b));
    lv_label_set_text(LC.line, l.name[0] ? b : "Typed in as coordinates");
    lv_label_set_text(LC.coord, l.name[0] ? c : "");
    lv_label_set_text(LC.change_txt, "Change");

    /* the time zone: the clock's, against the place's own */
    char cur[40];
    tz_cfg_load(cur, sizeof(cur));
    const tz_zone_t *zc = tz_find(cur), *zp = l.tz[0] ? tz_find(l.tz) : NULL;
    const time_t now = platform_time();
    bool dst, warn = false, ok = false;
    char oc[24], op[24];
    LC.tz_suggest[0] = 0;
    if (!zp || !zc) {
        if (zc) {
            tz_fmt_offset(tz_offset_at(zc->posix, now, &dst), oc, sizeof(oc));
            snprintf(b, sizeof(b), "Your clock follows %s (%s). Set it under Units if that is not right here.", zc->city, oc);
        } else snprintf(b, sizeof(b), "Choose the time zone under Units.");
    } else {
        const int32_t a = tz_offset_at(zc->posix, now, &dst), p = tz_offset_at(zp->posix, now, &dst);
        tz_fmt_offset(a, oc, sizeof(oc));
        tz_fmt_offset(p, op, sizeof(op));
        if (zc == zp || a == p) {
            ok = true;
            snprintf(b, sizeof(b), "Your clock is on the same time as this place (%s, %s).", zc->city, oc);
        } else {
            warn = true;
            snprintf(b, sizeof(b), "This place is on %s, your clock follows %s (%s).", op, zc->city, oc);
            snprintf(LC.tz_suggest, sizeof(LC.tz_suggest), "%s", zp->id);
            char t[64];
            snprintf(t, sizeof(t), "Use %s time", zp->city);
            lv_label_set_text(LC.tz_btn_txt, t);
        }
    }
    lv_label_set_text(LC.tz_msg, b);
    lv_obj_set_style_text_color(LC.tz_msg, lv_color_hex(warn ? UI_WARN : UI_WHITE), 0);
    lv_obj_set_style_text_opa(LC.tz_msg, warn ? LV_OPA_COVER : UI_OPA_T2, 0);
    lv_obj_set_hidden(LC.tz_icon, !ok && !warn);
    lv_image_set_src(LC.tz_icon, warn ? &img_li_alert_24 : &img_li_check_24);
    lv_obj_set_style_image_recolor(LC.tz_icon, lv_color_hex(warn ? UI_WARN : UI_GOOD), 0);
    lv_obj_set_hidden(LC.tz_btn, !warn);
}

static void page_changed(void)
{
    ui_loc_update();
    if (LC.page_changed) LC.page_changed();
}

static void on_change(lv_event_t *e) { ui_loc_open(lv_event_get_target_obj(e), page_changed); }

static void on_use_tz(lv_event_t *e)
{
    (void)e;
    if (!LC.tz_suggest[0]) return;
    tz_cfg_save(LC.tz_suggest);
    ui_units_changed();                                         /* every clock again */
    page_changed();
}

void ui_loc_build(lv_obj_t *p, int32_t pad, int32_t w, int32_t h, void (*changed)(void))
{
    (void)h;
    LC.page_changed = changed;
    /* the place */
    lv_obj_t *chip = ui_card(p, pad, 128, 64, 64, 30, 32);
    lv_obj_t *ic = ui_icon(chip, &img_li_pin_24, UI_WHITE, 0);
    lv_obj_center(ic);
    lv_obj_t *col = ui_col(p, 6, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, pad + 84, 118);
    LC.name = ui_label(col, "", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    LC.line = ui_label(col, "", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_width(LC.line, w - 2 * pad - 84 - 180);
    lv_label_set_long_mode(LC.line, LV_LABEL_LONG_MODE_WRAP);
    LC.coord = ui_label(col, "", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_t *b = pill(p, true, &img_li_search_24, "Change", &LC.change_txt);
    lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -pad, 132);
    ui_tap(b, on_change, NULL);

    hairline(p, pad, 260, w - 2 * pad);

    /* the time zone */
    lv_obj_t *t = ui_label(p, "Time zone", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, pad, 288);
    lv_obj_t *r = ui_row(p, 12, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(r, pad, 324);
    LC.tz_icon = ui_icon(r, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
    LC.tz_msg = wrap(r, "", 18, UI_OPA_T2, w - 2 * pad - 36 - 280);
    LC.tz_btn = pill(p, false, NULL, "", &LC.tz_btn_txt);
    lv_obj_align(LC.tz_btn, LV_ALIGN_TOP_RIGHT, -pad, 300);
    ui_tap(LC.tz_btn, on_use_tz, NULL);

    hairline(p, pad, 410, w - 2 * pad);

    /* what it is for */
    t = ui_label(p, "Used for", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, pad, 438);
    t = wrap(p, "The forecast, sunrise and sunset, and the air quality for the area. Your own sensors "
                "report from where they are.", 18, UI_OPA_T2, w - 2 * pad);
    lv_obj_set_pos(t, pad, 474);
    t = wrap(p, "Weather data by Open-Meteo.com (ECMWF forecast, CC BY 4.0).", 16, UI_OPA_T3, w - 2 * pad);
    lv_obj_set_pos(t, pad, 560);
}

/* ---------------------------------------------------------------- the sheet */
static void msg_set(const char *t, bool err)
{
    lv_label_set_text(LC.msg, t);
    lv_obj_set_style_text_color(LC.msg, lv_color_hex(err ? UI_WARN : UI_WHITE), 0);
    lv_obj_set_style_text_opa(LC.msg, err ? LV_OPA_COVER : UI_OPA_T2, 0);
}

static const char *HINT = "A town or village. Or coordinates, like 51.51, -0.13.";

/* typing: the keyboard up, a short card; results: no keyboard, the card down to the bottom */
static void mode_typing(bool typing)
{
    LC.typing = typing;
    lv_obj_set_hidden(LC.kb, !typing);
    lv_obj_set_height(LC.card, typing ? UI_H - KB_H - 2 * 40 : UI_H - 2 * 40);
    lv_obj_set_hidden(LC.list, typing);
    if (typing) lv_obj_add_state(LC.ta, LV_STATE_FOCUSED);
    else lv_obj_remove_state(LC.ta, LV_STATE_FOCUSED);
}

static void go_show(void)
{
    const bool ok = LC.searching || lv_textarea_get_text(LC.ta)[0];
    lv_obj_set_hidden(LC.go_spin, !LC.searching);
    lv_label_set_text(LC.go_txt, LC.searching ? "Searching\xE2\x80\xA6" : "Search");
    lv_obj_set_style_bg_opa(LC.go, ok ? UI_OPA_PILL : 90, 0);
    lv_obj_set_style_text_opa(LC.go_txt, ok ? LV_OPA_COVER : 150, 0);
}

static void sheet_close(void)
{
    LC.searching = false;
    lv_timer_pause(LC.poll);
    lv_obj_remove_state(LC.ta, LV_STATE_FOCUSED);
    lv_obj_set_hidden(LC.sheet, true);
}

static void on_pick(lv_event_t *e)
{
    const int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < 0 || i >= LC.n_res) return;
    location_cfg_save(&LC.res[i]);
    sheet_close();
    if (LC.changed) LC.changed();
}

static void list_show(void)
{
    lv_obj_clean(LC.list);
    location_t cur;
    const bool have = location_cfg_load(&cur);
    for (int i = 0; i < LC.n_res; i++) {
        const location_t *l = &LC.res[i];
        lv_obj_t *r = ui_row(LC.list, 16, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(r, lv_pct(100), RES_ROW_H);
        lv_obj_set_style_pad_hor(r, 18, 0);
        lv_obj_set_style_radius(r, 16, 0);
        lv_obj_set_style_bg_color(r, lv_color_white(), 0);
        const bool on = have && same_place(l, &cur) && !strcmp(l->name, cur.name);
        lv_obj_set_style_bg_opa(r, on ? 26 : LV_OPA_TRANSP, 0);
        ui_icon(r, on ? &img_li_check_24 : &img_li_pin_24, on ? UI_GOOD : UI_WHITE, on ? LV_OPA_COVER : UI_OPA_T2);
        lv_obj_t *c = ui_col(r, 2, LV_FLEX_ALIGN_START);
        lv_obj_set_flex_grow(c, 1);
        char b[160], k[48];
        fmt_coord(l->lat, l->lon, k, sizeof(k));
        ui_label(c, l->name[0] ? l->name : "These coordinates", UI_W600, 21, UI_WHITE, LV_OPA_COVER);
        fmt_where(l, b, sizeof(b));
        lv_obj_t *s = ui_label(c, l->name[0] ? b : "Typed in. The forecast is for this exact spot.", UI_W500, 17, UI_WHITE, UI_OPA_T2);
        lv_label_set_long_mode(s, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(s, SHEET_W - 2 * SH_PAD - 330);
        lv_obj_t *o = ui_label(r, k, UI_W500, 18, UI_WHITE, UI_OPA_T2);
        lv_obj_set_width(o, 210);
        lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_RIGHT, 0);
        ui_tap(r, on_pick, (void *)(intptr_t)i);
    }
    lv_obj_scroll_to_y(LC.list, 0, LV_ANIM_OFF);
}

/* what a search ended in (LVGL thread) */
static void search_end(const location_t *list, int n)
{
    LC.searching = false;
    lv_timer_pause(LC.poll);
    go_show();
    char b[160];
    if (n < 0) {
        msg_set("Couldn't search just now. Try again, or type the coordinates.", true);
        mode_typing(true);
        return;
    }
    if (n == 0) {
        snprintf(b, sizeof(b), "Nothing found for \xE2\x80\x9C%s\xE2\x80\x9D. Try the spelling, the nearest town, or coordinates.", LC.query);
        msg_set(b, true);
        mode_typing(true);
        return;
    }
    LC.n_res = n > LOC_RESULTS_MAX ? LOC_RESULTS_MAX : n;
    memcpy(LC.res, list, (size_t)LC.n_res * sizeof(location_t));
    if (LC.n_res == 1) snprintf(b, sizeof(b), "One place found. Tap it to use it.");
    else snprintf(b, sizeof(b), "%d places found. The district tells same-named places apart.", LC.n_res);
    msg_set(b, false);
    list_show();
    mode_typing(false);
}

static void search_cb(const location_t *list, int n, void *user)     /* firmware task: copy only */
{
    (void)user;
    if (n > LOC_RESULTS_MAX) n = LOC_RESULTS_MAX;
    if (n > 0) memcpy(LC.ans, list, (size_t)n * sizeof(location_t));
    LC.n_ans = n;
    LC.answered = true;
}

static void poll_cb(lv_timer_t *t)
{
    (void)t;
    if (LC.answered) { LC.answered = false; search_end(LC.ans, LC.n_ans); }
    else if (LC.searching && lv_tick_elaps(LC.search_t0) > SEARCH_TIMEOUT_MS) search_end(NULL, -1);
}

static void search(void)
{
    if (LC.searching) return;
    const char *q = lv_textarea_get_text(LC.ta);
    while (*q == ' ') q++;
    if (!*q) return;
    snprintf(LC.query, sizeof(LC.query), "%s", q);
    size_t k = strlen(LC.query);
    while (k && LC.query[k - 1] == ' ') LC.query[--k] = 0;

    double lat, lon;
    if (parse_coord(LC.query, &lat, &lon)) {                        /* coordinates: no network needed */
        location_t l;
        memset(&l, 0, sizeof(l));
        l.lat = lat;
        l.lon = lon;
        search_end(&l, 1);
        msg_set("Coordinates. Tap to use them.", false);
        return;
    }
    LC.answered = false;
    const esp_err_t err = location_search_async(LC.query, search_cb, NULL);
    if (err == ESP_ERR_INVALID_STATE) {
        msg_set("Searching needs Wi-Fi. Coordinates work without it.", true);
        return;
    }
    if (err != ESP_OK) { search_end(NULL, -1); return; }
    LC.searching = true;
    LC.search_t0 = lv_tick_get();
    lv_timer_resume(LC.poll);
    char b[96];
    snprintf(b, sizeof(b), "Looking for \xE2\x80\x9C%s\xE2\x80\x9D\xE2\x80\xA6", LC.query);
    msg_set(b, false);
    lv_obj_clean(LC.list);
    mode_typing(false);
    go_show();
}

static void on_go(lv_event_t *e) { (void)e; search(); }
static void on_close(lv_event_t *e) { (void)e; sheet_close(); }
static void on_kb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_READY) search();
    else sheet_close();                                                 /* LV_EVENT_CANCEL */
}
static void on_ta(lv_event_t *e)
{
    const lv_event_code_t c = lv_event_get_code(e);
    if (c == LV_EVENT_CLICKED && !LC.typing && !LC.searching) { mode_typing(true); msg_set(HINT, false); }
    if (c == LV_EVENT_VALUE_CHANGED) go_show();
}

static void style_ta(lv_obj_t *ta)
{
    lv_obj_set_style_bg_color(ta, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(ta, 30, 0);
    lv_obj_set_style_radius(ta, 16, 0);
    lv_obj_set_style_border_color(ta, lv_color_white(), 0);
    lv_obj_set_style_border_width(ta, 2, 0);
    lv_obj_set_style_border_opa(ta, 150, 0);
    lv_obj_set_style_shadow_width(ta, 0, 0);
    lv_obj_set_style_outline_width(ta, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(ta, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_pad_left(ta, 58, 0);
    lv_obj_set_style_pad_right(ta, 20, 0);
    lv_obj_set_style_pad_ver(ta, 16, 0);
    lv_obj_set_style_text_font(ta, ui_font(UI_W500, 26), 0);
    lv_obj_set_style_text_color(ta, lv_color_white(), 0);
    lv_obj_set_style_text_color(ta, lv_color_white(), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_opa(ta, 120, LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(ta, lv_color_white(), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(ta, 2, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_side(ta, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(ta, LV_OPA_TRANSP, LV_PART_CURSOR | LV_STATE_FOCUSED);
}

static void sheet_build(lv_obj_t *scr)
{
    LC.sheet = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_style_bg_color(LC.sheet, lv_color_hex(0x0B1430), 0);
    lv_obj_set_style_bg_opa(LC.sheet, LV_OPA_COVER, 0);      /* opaque: the page under it is not drawn */
    lv_obj_set_clickable(LC.sheet, true);                               /* nothing underneath */

    LC.card = ui_card(LC.sheet, (UI_W - SHEET_W) / 2, 40, SHEET_W, UI_H - KB_H - 2 * 40, LV_OPA_COVER, UI_RADIUS);
    lv_obj_set_style_bg_color(LC.card, lv_color_hex(0x202A46), 0);
    lv_obj_t *t = ui_label(LC.card, "Find your place", UI_W600, 28, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, SH_PAD, 30);
    lv_obj_t *x = ui_row(LC.card, 0, LV_FLEX_ALIGN_CENTER);                /* close */
    lv_obj_set_size(x, 48, 48);
    lv_obj_set_style_radius(x, 24, 0);
    lv_obj_set_style_bg_color(x, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(x, 30, 0);
    lv_obj_set_flex_align(x, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(x, 10);
    ui_icon(x, &img_li_x_22, UI_WHITE, LV_OPA_COVER);
    lv_obj_align(x, LV_ALIGN_TOP_RIGHT, -SH_PAD + 6, 24);
    ui_tap(x, on_close, NULL);

    LC.ta = lv_textarea_create(LC.card);
    lv_obj_set_pos(LC.ta, SH_PAD, FIELD_Y);
    lv_obj_set_size(LC.ta, SHEET_W - 2 * SH_PAD - 196, 64);
    lv_textarea_set_one_line(LC.ta, true);
    lv_textarea_set_max_length(LC.ta, QUERY_MAX);
    lv_textarea_set_placeholder_text(LC.ta, "Town or coordinates");
    style_ta(LC.ta);
    lv_obj_add_event_cb(LC.ta, on_ta, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(LC.ta, on_ta, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(LC.ta, on_go, LV_EVENT_READY, NULL);
    lv_obj_t *si = ui_icon(LC.card, &img_li_search_24, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(si, SH_PAD + 20, FIELD_Y + 20);

    LC.go = pill(LC.card, true, NULL, "Search", &LC.go_txt);
    lv_obj_set_size(LC.go, 180, 64);
    lv_obj_set_style_radius(LC.go, 32, 0);
    lv_obj_set_flex_align(LC.go, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    LC.go_spin = spinner(LC.go, 20, NAVY_TXT);
    lv_obj_move_to_index(LC.go_spin, 0);
    lv_obj_set_pos(LC.go, SHEET_W - SH_PAD - 180, FIELD_Y);
    ui_tap(LC.go, on_go, NULL);

    LC.msg = ui_label(LC.card, "", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(LC.msg, SH_PAD + 2, FIELD_Y + 80);
    lv_obj_set_width(LC.msg, SHEET_W - 2 * SH_PAD);
    lv_label_set_long_mode(LC.msg, LV_LABEL_LONG_MODE_WRAP);

    LC.list = ui_col(LC.card, 2, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(LC.list, SH_PAD - 18, LIST_Y + 18);
    lv_obj_set_size(LC.list, SHEET_W - 2 * SH_PAD + 36, UI_H - 2 * 40 - LIST_Y - 18 - 24);
    lv_obj_set_scrollable(LC.list, true);
    lv_obj_set_scroll_dir(LC.list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(LC.list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_width(LC.list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(LC.list, lv_color_white(), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(LC.list, 90, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(LC.list, 2, LV_PART_SCROLLBAR);

    LC.kb = lv_keyboard_create(LC.sheet);
    lv_obj_set_size(LC.kb, UI_W, KB_H);
    lv_obj_align(LC.kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_popovers(LC.kb, false);
    ui_kb_style(LC.kb);
    lv_keyboard_set_textarea(LC.kb, LC.ta);
    lv_obj_add_event_cb(LC.kb, on_kb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(LC.kb, on_kb, LV_EVENT_CANCEL, NULL);

    LC.poll = lv_timer_create(poll_cb, POLL_MS, NULL);
    lv_timer_pause(LC.poll);
}

void ui_loc_open(lv_obj_t *from, void (*changed)(void))
{
    if (!LC.sheet) sheet_build(lv_obj_get_screen(from));
    LC.changed = changed;
    LC.searching = false;
    LC.n_res = 0;
    lv_obj_clean(LC.list);
    lv_textarea_set_text(LC.ta, "");
    lv_keyboard_set_mode(LC.kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    if (lv_obj_get_group(LC.ta)) lv_group_focus_obj(LC.ta);             /* sim: the PC keyboard types too */
    mode_typing(true);
    msg_set(HINT, false);
    go_show();
    lv_obj_set_hidden(LC.sheet, false);
    lv_obj_move_foreground(LC.sheet);
}
