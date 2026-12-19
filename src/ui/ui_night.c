/*
 * ui_night.c  -  Night clock overlay
 */
#include "ui_night.h"
#include "ui_theme.h"
#include "platform_hooks.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define DRIFT_MIN 4                     /* minutes between drift steps (LCD image retention) */

static const uint32_t TONE_RGB[2] = {0xFFA23A, 0xFF3B2F};
static const metric_id_t ROW_M[3] = {M_IN_CO2, M_IN_TEMP, M_IN_HUM};

#define NIGHT_AMPM_LIFT 52             /* lifts the AM / PM onto the digits' baseline */

static struct {
    lv_obj_t *root, *body, *trow, *time, *ampm, *date, *rule, *row;
    lv_obj_t *icon[3], *val[3], *unit[3];
    void (*on_wake)(void);
    night_tone_t tone;
    bool shown;
    int last_min;
} N = {.last_min = -1};

/* ---------------------------------------------------------------- tone */
static void paint(void)
{
    const lv_color_t c = lv_color_hex(TONE_RGB[N.tone]);
    lv_obj_set_style_text_color(N.time, c, 0);
    lv_obj_set_style_text_color(N.ampm, c, 0);
    lv_obj_set_style_text_color(N.date, c, 0);
    lv_obj_set_style_bg_color(N.rule, c, 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_image_recolor(N.icon[i], c, 0);
        lv_obj_set_style_text_color(N.val[i], c, 0);
        lv_obj_set_style_text_color(N.unit[i], c, 0);
    }
}

/* a small orbit, one step every DRIFT_MIN minutes: never more than 8 px from centre */
static void drift(int min)
{
    static const int8_t P[8][2] = {{0, 0}, {6, 2}, {8, -4}, {2, -8}, {-4, -6}, {-8, -2}, {-6, 4}, {-2, 8}};
    const int k = (min / DRIFT_MIN) & 7;
    lv_obj_set_pos(N.body, P[k][0], P[k][1]);
}

/* ---------------------------------------------------------------- build */
static void on_tap(lv_event_t *e)
{
    (void)e;
    if (N.shown && N.on_wake) N.on_wake();
}

void ui_night_create(lv_obj_t *scr, void (*on_wake)(void))
{
    N.on_wake = on_wake;
    N.root = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_style_bg_color(N.root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(N.root, LV_OPA_COVER, 0);
    lv_obj_set_clickable(N.root, true);                      /* a touch only wakes: nothing underneath */
    lv_obj_set_scroll_chain(N.root, false);
    lv_obj_add_event_cb(N.root, on_tap, LV_EVENT_CLICKED, NULL);

    N.body = ui_box(N.root, 0, 0, UI_W, UI_H);

    N.trow = ui_row(N.body, 18, LV_FLEX_ALIGN_END);              /* digits + AM / PM on one baseline */
    N.time = ui_label(N.trow, "--:--", UI_W300, 280, 0xFFA23A, 235);
    lv_obj_set_style_text_letter_space(N.time, -6, 0);
    N.ampm = ui_label(N.trow, "", UI_W500, 64, 0xFFA23A, 235);
    lv_obj_set_style_margin_bottom(N.ampm, NIGHT_AMPM_LIFT, 0);
    lv_obj_align(N.trow, LV_ALIGN_TOP_MID, 0, 82);

    N.date = ui_label(N.body, "", UI_W500, 34, 0xFFA23A, 140);
    lv_obj_set_width(N.date, UI_W);
    lv_obj_set_style_text_align(N.date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(N.date, 0, 408);

    N.rule = ui_card(N.body, 360, 566, UI_W - 720, 1, 46, 0);

    static const lv_image_dsc_t *const ICON[3] = {&img_li_co2_30, &img_li_thermo_30, &img_li_drop_30};
    N.row = ui_row(N.body, 96, LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *it = ui_row(N.row, 14, LV_FLEX_ALIGN_CENTER);
        N.icon[i] = ui_icon(it, ICON[i], 0xFFA23A, LV_OPA_COVER);
        lv_obj_set_style_image_opa(N.icon[i], 204, 0);
        N.val[i] = ui_label(it, "--", UI_W500, 52, 0xFFA23A, 204);
        N.unit[i] = ui_label(it, "", UI_W500, 24, 0xFFA23A, 122);
    }
    lv_obj_align(N.row, LV_ALIGN_TOP_MID, 0, 606);

    N.tone = NIGHT_AMBER;
    paint();
    lv_obj_set_hidden(N.root, true);
}

/* ---------------------------------------------------------------- show / hide */
/* a cut, not a fade: fading a full-screen root is costly */
void ui_night_show(night_tone_t tone)
{
    if (tone != N.tone) { N.tone = tone; paint(); }
    if (N.shown) return;
    N.shown = true;
    N.last_min = -1;
    ui_night_tick(platform_time());
    lv_obj_set_hidden(N.root, false);
    lv_obj_move_foreground(N.root);                          /* over the status bar and any panel */
}

void ui_night_hide(void)
{
    if (!N.shown) return;
    N.shown = false;
    lv_obj_set_hidden(N.root, true);
}

bool ui_night_shown(void) { return N.shown; }
void ui_night_tick_force(void) { N.last_min = -1; ui_night_tick(platform_time()); }

/* ---------------------------------------------------------------- content */
void ui_night_tick(time_t now)
{
    if (!N.root) return;
    const int min = (int)((now / 60) % 1440);
    if (min == N.last_min) return;
    N.last_min = min;
    char b[48];
    ui_fmt_clock(now, b, sizeof(b));
    lv_label_set_text(N.time, b);
    const char *ap = ui_fmt_ampm(now);
    lv_label_set_text(N.ampm, ap);
    lv_obj_set_hidden(N.ampm, !*ap);
    ui_fmt_date(now, b, sizeof(b));
    lv_label_set_text(N.date, b);
    drift(min);
}

void ui_night_update(const ui_state_t *s)
{
    if (!N.root) return;
    char b[16];
    for (int i = 0; i < 3; i++) {
        const metric_id_t m = ROW_M[i];
        const bool live = ui_live(s, m);
        const float v = s->live.v[m];
        const char *u = "";
        if (!live || !isfinite(v)) snprintf(b, sizeof(b), "--");
        else if (m == M_IN_CO2) {
            long iv = lroundf(v);
            if (iv >= 1000) snprintf(b, sizeof(b), "%ld,%03ld", iv / 1000, iv % 1000);
            else snprintf(b, sizeof(b), "%ld", iv);
            u = "ppm";
        } else if (m == M_IN_TEMP) snprintf(b, sizeof(b), "%.1f\xC2\xB0", (double)u_temp(v));
        else { snprintf(b, sizeof(b), "%d", (int)lroundf(v)); u = "%"; }
        lv_label_set_text(N.val[i], b);
        lv_label_set_text(N.unit[i], live ? u : "");
        lv_obj_set_style_text_opa(N.val[i], live ? 204 : 102, 0);
    }
}
