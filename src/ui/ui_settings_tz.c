/*
 * ui_settings_tz.c  -  Settings > Units > Time zone picker
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "platform_hooks.h"
#include "tz_table.h"
#include <stdio.h>
#include <string.h>

#define NAVY_TXT 0x1B2A4A
#define CARD_W 1000
#define CARD_H 700
#define PAD 40
#define LIST_Y 186
#define ROW_H 66
#define CLOSE_MS 280

static struct {
    lv_obj_t *root, *tab[TZR_COUNT], *tab_txt[TZR_COUNT], *list;
    tz_region_t region;
    char cur[40];
    void (*changed)(void);
    lv_timer_t *close;
} T;

static void hm_at(time_t utc, int32_t off, char *b, size_t n)
{
    const long s = (long)(((utc + off) % 86400 + 86400) % 86400);
    const int h = (int)(s / 3600), m = (int)(s / 60 % 60);
    if (units_get()->clock_12h) snprintf(b, n, "%02d:%02d %s", (h + 11) % 12 + 1, m, h < 12 ? "AM" : "PM");
    else snprintf(b, n, "%02d:%02d", h, m);
}

static void tabs_show(void)
{
    for (int r = 0; r < TZR_COUNT; r++) {
        const bool on = r == (int)T.region;
        lv_obj_set_style_bg_opa(T.tab[r], on ? UI_OPA_PILL : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(T.tab_txt[r], lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(T.tab_txt[r], on ? LV_OPA_COVER : UI_OPA_T2, 0);
    }
}

static void close_cb(lv_timer_t *t)
{
    (void)t;
    lv_timer_pause(T.close);
    lv_obj_set_hidden(T.root, true);
}

/* the mark follows T.cur; rows keep their zone index as user data */
static void list_mark(void)
{
    const uint32_t n = lv_obj_get_child_count(T.list);
    for (uint32_t k = 0; k < n; k++) {
        lv_obj_t *r = lv_obj_get_child(T.list, (int32_t)k);
        const bool on = !strcmp(tz_zones[(intptr_t)lv_obj_get_user_data(r)].id, T.cur);
        lv_obj_set_style_bg_opa(r, on ? 26 : LV_OPA_TRANSP, 0);
        lv_obj_set_style_opa(lv_obj_get_child(r, 0), on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
}

static void on_zone(lv_event_t *e)
{
    const tz_zone_t *z = &tz_zones[(intptr_t)lv_event_get_user_data(e)];
    snprintf(T.cur, sizeof(T.cur), "%s", z->id);
    tz_cfg_save(z->id);
    if (T.changed) T.changed();
    list_mark();                                                /* the mark moves, then it closes */
    lv_timer_reset(T.close);
    lv_timer_resume(T.close);
}

static void list_show(void)
{
    const int32_t y = lv_obj_get_scroll_y(T.list);
    lv_obj_clean(T.list);
    const time_t now = platform_time();
    lv_obj_t *sel = NULL;
    for (int i = 0; i < tz_count; i++) {
        const tz_zone_t *z = &tz_zones[i];
        if (z->region != T.region) continue;
        const bool on = !strcmp(z->id, T.cur);
        lv_obj_t *r = ui_row(T.list, 16, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(r, lv_pct(100), ROW_H);
        lv_obj_set_style_pad_hor(r, 18, 0);
        lv_obj_set_style_radius(r, 16, 0);
        lv_obj_set_style_bg_color(r, lv_color_white(), 0);
        lv_obj_set_user_data(r, (void *)(intptr_t)i);
        ui_icon(r, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
        lv_obj_t *c = ui_col(r, 0, LV_FLEX_ALIGN_START);
        lv_obj_set_flex_grow(c, 1);
        ui_label(c, z->city, UI_W600, 20, UI_WHITE, LV_OPA_COVER);
        ui_label(c, z->country, UI_W500, 16, UI_WHITE, UI_OPA_T2);
        bool dst;
        const int32_t off = tz_offset_at(z->posix, now, &dst);
        char b[24];
        tz_fmt_offset(off, b, sizeof(b));
        lv_obj_t *o = ui_label(r, b, UI_W500, 18, UI_WHITE, UI_OPA_T2);
        lv_obj_set_width(o, 120);
        lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_RIGHT, 0);
        hm_at(now, off, b, sizeof(b));
        lv_obj_t *h = ui_label(r, b, UI_W600, 20, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_width(h, 116);
        lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_RIGHT, 0);
        ui_tap(r, on_zone, (void *)(intptr_t)i);
        if (on) sel = r;
    }
    list_mark();
    lv_obj_update_layout(T.list);
    lv_obj_scroll_to_y(T.list, y, LV_ANIM_OFF);
    if (sel) {                                                  /* the zone in use, centred */
        const int32_t top = lv_obj_get_y(sel) - (lv_obj_get_height(T.list) - ROW_H) / 2;
        lv_obj_scroll_to_y(T.list, top > 0 ? top : 0, LV_ANIM_OFF);
    }
}

static void on_tab(lv_event_t *e)
{
    T.region = (tz_region_t)(intptr_t)lv_event_get_user_data(e);
    tabs_show();
    lv_obj_scroll_to_y(T.list, 0, LV_ANIM_OFF);
    list_show();
}

static void on_done(lv_event_t *e)
{
    (void)e;
    lv_obj_set_hidden(T.root, true);
}

static void build(lv_obj_t *scr)
{
    T.root = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_style_bg_color(T.root, lv_color_hex(0x0B1430), 0);
    lv_obj_set_style_bg_opa(T.root, LV_OPA_COVER, 0);      /* opaque: the page under it is not drawn */
    lv_obj_set_clickable(T.root, true);                                 /* nothing underneath */

    lv_obj_t *c = ui_card(T.root, (UI_W - CARD_W) / 2, (UI_H - CARD_H) / 2, CARD_W, CARD_H, LV_OPA_COVER, UI_RADIUS);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x202A46), 0);
    lv_obj_t *t = ui_label(c, "Time zone", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, PAD, 32);
    t = ui_label(c, "Pick the city whose clock this display follows. Summer time changes by itself.",
                 UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(t, PAD, 76);

    /* region tabs, the Settings segmented style */
    lv_obj_t *g = ui_row(c, 4, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(g, PAD, 114);
    lv_obj_set_style_pad_all(g, 5, 0);
    lv_obj_set_style_radius(g, 26, 0);
    lv_obj_set_style_bg_color(g, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(g, 26, 0);
    for (int r = 0; r < TZR_COUNT; r++) {
        T.tab[r] = ui_row(g, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(T.tab[r], 22, 0);
        lv_obj_set_style_pad_ver(T.tab[r], 10, 0);
        lv_obj_set_style_radius(T.tab[r], 21, 0);
        lv_obj_set_style_bg_color(T.tab[r], lv_color_white(), 0);
        T.tab_txt[r] = ui_label(T.tab[r], tz_region_name((tz_region_t)r), UI_W600, 19, UI_WHITE, UI_OPA_T2);
        ui_tap(T.tab[r], on_tab, (void *)(intptr_t)r);
    }

    lv_obj_t *hr = ui_card(c, PAD, LIST_Y - 8, CARD_W - 2 * PAD, 1, 38, 0);
    lv_obj_set_style_bg_color(hr, lv_color_white(), 0);
    T.list = ui_col(c, 2, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(T.list, PAD - 18, LIST_Y);
    lv_obj_set_size(T.list, CARD_W - 2 * PAD + 36, CARD_H - LIST_Y - 104);
    lv_obj_set_scrollable(T.list, true);
    lv_obj_set_scroll_dir(T.list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(T.list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_width(T.list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(T.list, lv_color_white(), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(T.list, 90, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(T.list, 2, LV_PART_SCROLLBAR);
    hr = ui_card(c, PAD, CARD_H - 96, CARD_W - 2 * PAD, 1, 38, 0);
    lv_obj_set_style_bg_color(hr, lv_color_white(), 0);

    lv_obj_t *b = ui_row(c, 0, LV_FLEX_ALIGN_CENTER);                    /* the Keys sheet's Done */
    lv_obj_set_height(b, 52);
    lv_obj_set_style_pad_hor(b, 24, 0);
    lv_obj_set_style_radius(b, 26, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, UI_OPA_PILL, 0);
    lv_obj_set_ext_click_area(b, 8);
    ui_label(b, "Done", UI_W600, 20, NAVY_TXT, LV_OPA_COVER);
    lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, -PAD, -22);
    ui_tap(b, on_done, NULL);

    T.close = lv_timer_create(close_cb, CLOSE_MS, NULL);
    lv_timer_pause(T.close);
}

void ui_tz_open(lv_obj_t *from, void (*changed)(void))
{
    if (!T.root) build(lv_obj_get_screen(from));
    T.changed = changed;
    tz_cfg_load(T.cur, sizeof(T.cur));
    const tz_zone_t *z = tz_find(T.cur);
    T.region = z ? (tz_region_t)z->region : TZR_ASIA;
    tabs_show();
    lv_obj_scroll_to_y(T.list, 0, LV_ANIM_OFF);
    lv_obj_set_hidden(T.root, false);
    lv_obj_move_foreground(T.root);
    list_show();
}
