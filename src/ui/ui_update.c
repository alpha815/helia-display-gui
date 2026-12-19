/*
 * ui_update.c  -  System screen (update, restart, reset)
 */
#include "ui_update.h"
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_night.h"
#include "platform_hooks.h"
#include <stdio.h>
#include <string.h>

#define COL_W 760
#define POLL_MS 250
#define NAVY_TXT 0x1B2A4A

static struct {
    lv_obj_t *root, *col, *spin, *alert, *title, *stage, *pct, *bar, *bytes;
    lv_obj_t *vers, *v_cur, *v_new, *note, *err, *ok;
    bool busy;
} UP;

bool ui_update_shown(void) { return UP.root && !lv_obj_is_hidden(UP.root); }

static void show(bool on)
{
    if (on == ui_update_shown()) {
        if (on && lv_obj_get_index(UP.root) != (int32_t)lv_obj_get_child_count(lv_obj_get_parent(UP.root)) - 1)
            lv_obj_move_foreground(UP.root);                  /* a sheet opened later stays below */
        return;
    }
    lv_obj_set_hidden(UP.root, !on);
    if (on) {
        lv_obj_move_foreground(UP.root);
        if (ui_night_shown()) ui_night_hide();
    }
    ui_pause_check();                                         /* the buddy rests under it */
    LV_LOG_USER("system screen %s", on ? "up" : "down");
}

static void fmt_mb(uint32_t bytes, char *b, size_t n) { snprintf(b, n, "%.1f", (double)bytes / (1024.0 * 1024.0)); }

static void render(const ota_status_t *o)
{
    const bool failed = o->state == OTA_FAILED, waiting = o->state == OTA_VERIFYING || o->state == OTA_RESTARTING;
    char b[128], x[16], y[16];
    lv_obj_set_hidden(UP.spin, !waiting);
    lv_obj_set_hidden(UP.alert, !failed);
    lv_label_set_text(UP.title, failed ? "The update didn't finish" : "Updating Helia");

    const char *nv = o->new_version[0] ? o->new_version : "the new version";
    switch (o->state) {
    case OTA_DOWNLOADING: snprintf(b, sizeof(b), "Downloading the update"); break;
    case OTA_VERIFYING:   snprintf(b, sizeof(b), "Checking the update"); break;
    case OTA_RESTARTING:  snprintf(b, sizeof(b), "Restarting into %s", nv); break;
    default:              snprintf(b, sizeof(b), "Helia is still on %s. Nothing was changed.", o->cur_version); break;
    }
    lv_label_set_text(UP.stage, b);

    const int pct = o->state == OTA_RESTARTING ? 100 : o->percent;
    lv_obj_set_hidden(UP.pct, failed || pct < 0);
    if (pct >= 0) lv_label_set_text_fmt(UP.pct, "%d %%", pct);
    lv_obj_set_hidden(UP.bar, false);
    lv_bar_set_value(UP.bar, pct >= 0 ? pct : o->state == OTA_VERIFYING ? 100 : 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(UP.bar, lv_color_hex(failed ? UI_BAD : UI_WHITE), LV_PART_INDICATOR);

    lv_obj_set_hidden(UP.bytes, !o->total);
    if (o->total) {
        fmt_mb(o->done, x, sizeof(x));
        fmt_mb(o->total, y, sizeof(y));
        lv_label_set_text_fmt(UP.bytes, "%s of %s MB", x, y);
    }

    lv_obj_set_hidden(UP.vers, false);
    lv_label_set_text(UP.v_cur, o->cur_version[0] ? o->cur_version : "--");
    lv_label_set_text(UP.v_new, o->new_version[0] ? o->new_version : "--");

    lv_obj_set_hidden(UP.note, failed);
    lv_obj_set_hidden(UP.err, !failed);
    lv_obj_set_hidden(UP.ok, !failed);
    if (failed) lv_label_set_text(UP.err, o->error[0] ? o->error : "Something went wrong.");
}

static void poll_cb(lv_timer_t *t)
{
    (void)t;
    if (UP.busy) return;                                      /* restarting: stays until it does */
    ota_status_t o;
    ota_get_status(&o);
    show(o.state != OTA_IDLE);
    if (o.state != OTA_IDLE) render(&o);
}

static void on_ok(lv_event_t *e)
{
    (void)e;
    ota_dismiss();
    show(false);
}

void ui_update_busy(const char *title, const char *text)
{
    UP.busy = true;
    lv_obj_set_hidden(UP.spin, false);
    lv_obj_set_hidden(UP.alert, true);
    lv_label_set_text(UP.title, title);
    lv_label_set_text(UP.stage, text);
    lv_obj_t *const OFF[] = {UP.pct, UP.bar, UP.bytes, UP.vers, UP.note, UP.err, UP.ok};
    for (size_t i = 0; i < sizeof(OFF) / sizeof(OFF[0]); i++) lv_obj_set_hidden(OFF[i], true);
    show(true);
}

/* ---------------------------------------------------------------- build */
static lv_obj_t *centred(lv_obj_t *parent, const char *t, ui_weight_t w, int32_t px, uint32_t rgb, lv_opa_t opa)
{
    lv_obj_t *l = ui_label(parent, t, w, px, rgb, opa);
    lv_obj_set_width(l, COL_W);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

static lv_obj_t *version_card(lv_obj_t *parent, const char *key, lv_obj_t **val)
{
    lv_obj_t *c = ui_col(parent, 4, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(c, 280, 96);
    lv_obj_set_style_radius(c, 22, 0);
    lv_obj_set_style_bg_color(c, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(c, 22, 0);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_label(c, key, UI_W500, 17, UI_WHITE, UI_OPA_T2);
    *val = ui_label(c, "", UI_W600, 28, UI_WHITE, LV_OPA_COVER);
    return c;
}

void ui_update_create(lv_obj_t *scr)
{
    UP.root = lv_image_create(scr);                           /* the data screens' navy */
    lv_image_set_src(UP.root, ui_data_bg());
    ui_cover(UP.root);
    lv_obj_set_pos(UP.root, 0, 0);
    lv_obj_set_size(UP.root, UI_W, UI_H);
    lv_obj_set_clickable(UP.root, true);                       /* nothing below gets a touch */
    lv_obj_set_scrollable(UP.root, false);
    lv_obj_set_hidden(UP.root, true);

    UP.col = ui_col(UP.root, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(UP.col, COL_W);
    lv_obj_center(UP.col);

    lv_obj_t *mark = ui_box(UP.col, 0, 0, 64, 64);            /* spinner or "!" */
    UP.spin = lv_spinner_create(mark);
    lv_obj_set_size(UP.spin, 64, 64);
    lv_obj_set_clickable(UP.spin, false);
    lv_spinner_set_anim_params(UP.spin, 1000, 240);
    lv_obj_set_style_arc_width(UP.spin, 5, LV_PART_MAIN);
    lv_obj_set_style_arc_color(UP.spin, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(UP.spin, 46, LV_PART_MAIN);
    lv_obj_set_style_arc_width(UP.spin, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(UP.spin, lv_color_white(), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(UP.spin, true, LV_PART_INDICATOR);
    UP.alert = ui_row(mark, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(UP.alert, 64, 64);
    lv_obj_set_style_radius(UP.alert, 32, 0);
    lv_obj_set_style_bg_color(UP.alert, lv_color_hex(UI_BAD), 0);
    lv_obj_set_style_bg_opa(UP.alert, LV_OPA_COVER, 0);
    lv_obj_set_flex_align(UP.alert, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_icon(UP.alert, &img_li_alert_24, NAVY_TXT, LV_OPA_COVER);

    UP.title = centred(UP.col, "", UI_W600, 40, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_margin_top(UP.title, 24, 0);
    UP.stage = centred(UP.col, "", UI_W500, 22, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_margin_top(UP.stage, 8, 0);
    UP.pct = centred(UP.col, "", UI_W300, 64, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_margin_top(UP.pct, 24, 0);

    UP.bar = lv_bar_create(UP.col);
    lv_obj_set_size(UP.bar, COL_W, 14);
    lv_obj_set_style_margin_top(UP.bar, 20, 0);
    lv_bar_set_range(UP.bar, 0, 100);
    lv_obj_set_style_radius(UP.bar, 7, LV_PART_MAIN);
    lv_obj_set_style_bg_color(UP.bar, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(UP.bar, 40, LV_PART_MAIN);
    lv_obj_set_style_radius(UP.bar, 7, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(UP.bar, LV_OPA_COVER, LV_PART_INDICATOR);
    UP.bytes = centred(UP.col, "", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_margin_top(UP.bytes, 12, 0);

    UP.vers = ui_row(UP.col, 18, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_margin_top(UP.vers, 36, 0);
    version_card(UP.vers, "Current firmware", &UP.v_cur);
    ui_icon(UP.vers, &img_li_chev_22, UI_WHITE, UI_OPA_T2);
    version_card(UP.vers, "New firmware", &UP.v_new);

    UP.note = centred(UP.col, "Keep Helia plugged in. It restarts by itself when the update is done.",
                      UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_margin_top(UP.note, 36, 0);
    UP.err = centred(UP.col, "", UI_W600, 20, UI_BAD, LV_OPA_COVER);
    lv_obj_set_style_margin_top(UP.err, 32, 0);

    UP.ok = ui_row(UP.col, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(UP.ok, 52);
    lv_obj_set_style_pad_hor(UP.ok, 48, 0);
    lv_obj_set_style_radius(UP.ok, 26, 0);
    lv_obj_set_style_bg_color(UP.ok, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(UP.ok, UI_OPA_PILL, 0);
    lv_obj_set_style_margin_top(UP.ok, 24, 0);
    ui_label(UP.ok, "OK", UI_W600, 20, NAVY_TXT, LV_OPA_COVER);
    ui_tap(UP.ok, on_ok, NULL);

    lv_timer_create(poll_cb, POLL_MS, NULL);
    poll_cb(NULL);
}
