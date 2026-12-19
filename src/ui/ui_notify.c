/*
 * ui_notify.c  -  Status-bar notifications
 */
#include "ui_env.h"
#include "ui_notify.h"
#include "ui_theme.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define PANEL_W 480
#define PANEL_MS 30000           /* the details panel closes itself after 30 s */

typedef struct {
    lv_obj_t *chip, *icon, *txt;
    bool on, open;
    uint32_t open_until;
    uint32_t rgb;
    const lv_image_dsc_t *img;
    ui_page_t page;
    char title[64], detail[256];
} note_t;

static struct {
    note_t n[NOTE_COUNT];
    lv_obj_t *overlay, *panel, *p_disc, *p_icon, *p_title, *p_detail, *p_go, *p_go_txt;
    int shown;                   /* note in the panel, -1 = closed */
    uint32_t panel_until;
    uint32_t open_ms;
} N = {.shown = -1};

static const char *const PAGE_NAME[] = {"Home", "Forecast", "Outside", "Bedroom", "Settings"};

/* ---------------------------------------------------------------- chips */
static void set_open(note_t *n, bool open)
{
    n->open = open;
    lv_obj_set_hidden(n->txt, !open);
    lv_obj_set_style_pad_right(n->chip, open ? 16 : 10, 0);
}

static void panel_close(void)
{
    if (N.shown < 0) return;
    N.shown = -1;
    lv_obj_set_hidden(N.overlay, true);
}

/* the Settings section a note's button opens: the forecast's is "no place set" (Location) */
static ui_set_sect_t note_sect(int i) { return i == NOTE_OWM ? SET_LOC : SET_DB; }

static void panel_fill(int i)
{
    const note_t *n = &N.n[i];
    lv_obj_set_style_bg_color(N.p_disc, lv_color_hex(n->rgb), 0);
    lv_image_set_src(N.p_icon, n->img);
    lv_label_set_text(N.p_title, n->title);
    lv_label_set_text(N.p_detail, n->detail);
    lv_obj_set_hidden(N.p_go, n->page == PAGE_HOME);
    if (n->page == PAGE_SETTINGS) lv_label_set_text(N.p_go_txt, note_sect(i) == SET_LOC ? "Open Location settings"
                                                                                                 : "Open Database settings");
    else if (n->page != PAGE_HOME) lv_label_set_text_fmt(N.p_go_txt, "Open %s", PAGE_NAME[n->page]);
}

static void on_chip(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (N.shown == i) { panel_close(); return; }
    N.shown = i;
    N.panel_until = lv_tick_get() + PANEL_MS;
    panel_fill(i);
    lv_obj_set_hidden(N.overlay, false);
    lv_obj_move_foreground(N.overlay);
}

static void on_go(lv_event_t *e)
{
    (void)e;
    ui_page_t p = N.shown >= 0 ? N.n[N.shown].page : PAGE_HOME;
    panel_close();
    if (p == PAGE_SETTINGS) ui_settings_section(note_sect(N.shown));
    if (p != PAGE_HOME) ui_goto(p);
}

static void on_outside(lv_event_t *e)
{
    if (lv_event_get_target_obj(e) == N.overlay) panel_close();     /* a tap beside the panel */
}

static void tick_cb(lv_timer_t *t)
{
    (void)t;
    const uint32_t now = lv_tick_get();
    for (int i = 0; i < NOTE_COUNT; i++) {
        note_t *n = &N.n[i];
        if (n->on && n->open && (int32_t)(now - n->open_until) >= 0) set_open(n, false);
    }
    if (N.shown >= 0 && (int32_t)(now - N.panel_until) >= 0) panel_close();
}

/* ---------------------------------------------------------------- build */
static void build_panel(void)
{
    lv_obj_t *scr = lv_screen_active();
    N.overlay = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_clickable(N.overlay, true);
    lv_obj_add_event_cb(N.overlay, on_outside, LV_EVENT_CLICKED, NULL);

    N.panel = ui_card(N.overlay, 0, 0, PANEL_W, LV_SIZE_CONTENT, LV_OPA_COVER, 24);
    lv_obj_set_style_bg_color(N.panel, lv_color_hex(UI_PILL_TEXT), 0);
    lv_obj_set_style_pad_all(N.panel, 22, 0);
    lv_obj_set_style_shadow_width(N.panel, 40, 0);
    lv_obj_set_style_shadow_opa(N.panel, 110, 0);
    lv_obj_set_style_shadow_offset_y(N.panel, 10, 0);
    lv_obj_set_clickable(N.panel, true);                 /* taps on the panel don't close it */
    lv_obj_align(N.panel, LV_ALIGN_TOP_RIGHT, -36, 84);
    lv_obj_set_flex_flow(N.panel, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *hr = ui_row(N.panel, 14, LV_FLEX_ALIGN_CENTER);
    N.p_disc = ui_card(hr, 0, 0, 40, 40, LV_OPA_COVER, 20);
    N.p_icon = ui_icon(N.p_disc, &img_li_db_20, UI_PILL_TEXT, LV_OPA_COVER);
    lv_obj_center(N.p_icon);
    N.p_title = ui_label(hr, "", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_width(N.p_title, PANEL_W - 44 - 54);
    lv_label_set_long_mode(N.p_title, LV_LABEL_LONG_MODE_WRAP);

    N.p_detail = ui_label(N.panel, "", UI_W500, 19, UI_WHITE, UI_OPA_T2);
    lv_obj_set_width(N.p_detail, PANEL_W - 44);
    lv_label_set_long_mode(N.p_detail, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_line_space(N.p_detail, 5, 0);
    lv_obj_set_style_margin_top(N.p_detail, 14, 0);

    N.p_go = ui_row(N.panel, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(N.p_go, 44);
    lv_obj_set_style_pad_hor(N.p_go, 20, 0);
    lv_obj_set_style_radius(N.p_go, 22, 0);
    lv_obj_set_style_bg_color(N.p_go, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(N.p_go, UI_OPA_PILL, 0);
    lv_obj_set_style_margin_top(N.p_go, 18, 0);
    N.p_go_txt = ui_label(N.p_go, "", UI_W600, 18, UI_PILL_TEXT, LV_OPA_COVER);
    ui_tap(N.p_go, on_go, NULL);

    lv_obj_set_hidden(N.overlay, true);
}

void ui_notify_init(lv_obj_t *status_row)
{
    lv_obj_t *row = ui_row(status_row, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_move_to_index(row, 0);
    /* created right to left on screen: the first id ends up nearest the clock */
    for (int i = NOTE_COUNT - 1; i >= 0; i--) {
        note_t *n = &N.n[i];
        n->chip = ui_row(row, 8, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_height(n->chip, 40);
        lv_obj_set_style_min_width(n->chip, 40, 0);
        lv_obj_set_style_pad_left(n->chip, 10, 0);
        lv_obj_set_style_radius(n->chip, 20, 0);
        lv_obj_set_style_bg_opa(n->chip, UI_OPA_PILL, 0);
        n->icon = ui_icon(n->chip, &img_li_db_20, UI_PILL_TEXT, LV_OPA_COVER);
        n->txt = ui_label(n->chip, "", UI_W600, 18, UI_PILL_TEXT, LV_OPA_COVER);
        ui_tap(n->chip, on_chip, (void *)(intptr_t)i);
        set_open(n, false);
        lv_obj_set_hidden(n->chip, true);
    }
    build_panel();
    const char *ms = ui_env("UI_NOTE_MS");        /* debug: shorter open time for snapshots */
    N.open_ms = ms && atoi(ms) > 0 ? (uint32_t)atoi(ms) : UI_NOTE_OPEN_MS;
    lv_timer_create(tick_cb, ms ? 100 : 1000, NULL);
}

/* ---------------------------------------------------------------- state */
void ui_notify_set(note_id_t id, bool on, const lv_image_dsc_t *icon, uint32_t rgb,
                   const char *title, const char *detail, ui_page_t page)
{
    if (id >= NOTE_COUNT) return;
    note_t *n = &N.n[id];
    if (!on) {
        if (!n->on) return;
        n->on = false;
        lv_obj_set_hidden(n->chip, true);
        if (N.shown == (int)id) panel_close();
        return;
    }
    n->img = icon;
    n->rgb = rgb;
    n->page = page;
    snprintf(n->title, sizeof(n->title), "%s", title);
    snprintf(n->detail, sizeof(n->detail), "%s", detail ? detail : "");
    lv_image_set_src(n->icon, icon);
    lv_obj_set_style_bg_color(n->chip, lv_color_hex(rgb), 0);
    lv_label_set_text(n->txt, title);

    if (!n->on) {                /* newly fired: open with the full text; only the newest stays open */
        n->on = true;
        lv_obj_set_hidden(n->chip, false);
        for (int i = 0; i < NOTE_COUNT; i++)
            if (N.n[i].open && i != (int)id) set_open(&N.n[i], false);
        set_open(n, true);
        n->open_until = lv_tick_get() + N.open_ms;
    }
    if (N.shown == (int)id) panel_fill(id);
}
