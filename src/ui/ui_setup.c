/*
 * ui_setup.c  -  First-start setup flow
 */
#include "ui_env.h"
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_comp.h"
#include "platform_hooks.h"
#include "climate_model.h"
#include "weather_model.h"
#include "tz_table.h"
#include "ui_life.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the Settings geometry (ui_settings.c): the Wi-Fi section page moves in unchanged */
#define LIST_X 32
#define LIST_W 300
#define PANEL_X (LIST_X + LIST_W + 16)
#define PANEL_W (UI_W - 32 - PANEL_X)
#define CARD_Y 96
#define CARD_H (UI_H - 32 - CARD_Y)
#define OPA_CARD 18
#define PAD 36
#define NAVY_TXT 0x1B2A4A
#define POLL_MS 400
#define GIVE_UP_S 20                    /* a source with no answer by then shows amber */
#define STAGE_X 38                      /* Welcome: where the buddy's 360×300 stage goes */
#define STAGE_Y 160
#define FLOWER_CX (STAGE_X + 229)       /* the flower's centre line in it (ui_life: 112 + 234 / 2) */
#define PAGES_MS 900                    /* "Getting the pages ready" stays up at least this long */

typedef enum { ST_WELCOME, ST_WIFI, ST_TIME, ST_LOC, ST_KEYS, ST_READY, ST_COUNT } step_t;
#define N_ITEMS 5                        /* Wi-Fi, Time, Location, Keys, Getting ready */
#define N_STEPS (N_ITEMS - 1)            /* the numbered ones */
static const char *const ITEM[N_ITEMS] = {"Wi-Fi", "Time", "Location", "Keys", "Getting ready"};
static const char *const ITEM_SUB[N_ITEMS] = {"Your network", "The clock", "For the forecast", "Your database", "First readings"};
/* the steps that are a Settings section, borrowed */
static int borrow_of(step_t s) { return s == ST_WIFI ? SET_WIFI : s == ST_LOC ? SET_LOC : -1; }

typedef enum { R_WIFI, R_CLOCK, R_DB, R_OWM, R_PAGES, R_COUNT } row_t;
typedef enum { RS_WAIT, RS_BUSY, RS_OK, RS_WARN } rs_t;
static const char *const ROW_TITLE[R_COUNT] = {"Wi-Fi", "Clock", "Database", "Forecast", "Pages"};

static struct {
    lv_obj_t *root, *welcome, *main, *panel, *step_lbl;
    lv_obj_t *item[N_ITEMS], *item_num[N_ITEMS], *item_chk[N_ITEMS], *item_txt[N_ITEMS], *item_sub[N_ITEMS];
    lv_obj_t *page[ST_COUNT];           /* Time, Keys, Getting ready (Wi-Fi is borrowed) */
    lv_obj_t *back, *next, *next_txt;
    step_t step;
    int borrowed;                       /* the Settings section in the panel, -1 none */
    lv_timer_t *poll;
    /* time */
    lv_obj_t *t_clock, *t_ampm, *t_date, *t_spin, *t_icon, *t_msg, *t_city, *t_hint, *t_seg[2], *t_seg_txt[2];
    /* keys */
    lv_obj_t *k_icon[KEY_COUNT], *k_state[KEY_COUNT], *k_note, *k_server;
    /* getting ready */
    lv_obj_t *r_spin[R_COUNT], *r_icon[R_COUNT], *r_title[R_COUNT], *r_msg[R_COUNT];
    lv_obj_t *f_spin, *f_icon, *f_txt;
    rs_t rs[R_COUNT];
    uint32_t r_t0, pages_t0;
    bool pages_done, kicked;
} SU;

bool ui_setup_active(void) { return SU.root != NULL; }

/* ---------------------------------------------------------------- small widgets */
static lv_obj_t *spinner(lv_obj_t *parent, int32_t size)
{
    lv_obj_t *s = lv_spinner_create(parent);
    lv_obj_set_size(s, size, size);
    lv_obj_set_clickable(s, false);
    lv_spinner_set_anim_params(s, 900, 240);
    lv_obj_set_style_arc_width(s, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s, 56, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s, lv_color_white(), LV_PART_INDICATOR);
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

static lv_obj_t *wrap(lv_obj_t *p, const char *t, ui_weight_t wt, int32_t px, lv_opa_t opa, int32_t w)
{
    lv_obj_t *l = ui_label(p, t, wt, px, UI_WHITE, opa);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

static void hairline(lv_obj_t *p, int32_t x, int32_t y, int32_t w)
{
    lv_obj_t *l = ui_card(p, x, y, w, 1, 38, 0);
    lv_obj_set_style_bg_color(l, lv_color_white(), 0);
}

/* a status line's icon: a spinner, a green tick, an amber "!" or nothing (waiting) */
static void status_icon(lv_obj_t *spin, lv_obj_t *icon, rs_t s)
{
    lv_obj_set_hidden(spin, s != RS_BUSY);
    lv_obj_set_hidden(icon, s == RS_BUSY || s == RS_WAIT);
    if (s == RS_OK || s == RS_WARN) {
        lv_image_set_src(icon, s == RS_OK ? &img_li_check_24 : &img_li_alert_24);
        lv_obj_set_style_image_recolor(icon, lv_color_hex(s == RS_OK ? UI_GOOD : UI_WARN), 0);
    }
}

static lv_obj_t *page(lv_obj_t *panel, const char *title, const char *sub)
{
    lv_obj_t *p = ui_box(panel, 0, 0, PANEL_W, CARD_H);
    lv_obj_t *t = ui_label(p, title, UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, PAD, 30);
    t = ui_label(p, sub, UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(t, PAD, 72);
    return p;
}

/* ---------------------------------------------------------------- steps */
static bool step_ok(step_t s);
static void show(void);

static void go(step_t s)
{
    const int want = borrow_of(s);
    if (SU.borrowed >= 0 && SU.borrowed != want) {               /* give Settings its section back */
        ui_settings_return((ui_set_sect_t)SU.borrowed);
        SU.borrowed = -1;
    }
    if (want >= 0 && SU.borrowed < 0) {
        lv_obj_t *p = ui_settings_borrow((ui_set_sect_t)want);
        lv_obj_set_parent(p, SU.panel);
        lv_obj_set_pos(p, 0, 0);
        SU.borrowed = want;
    }
    if (s == ST_READY && SU.step != ST_READY) {
        SU.r_t0 = lv_tick_get();
        SU.pages_t0 = 0;
        SU.pages_done = false;
        SU.kicked = false;
    }
    SU.step = s;
    show();
}

static void finish(void)
{
    setup_set_done();
    if (SU.borrowed >= 0) { ui_settings_return((ui_set_sect_t)SU.borrowed); SU.borrowed = -1; }
    ui_reload();                                                 /* Home underneath, up to date */
    lv_timer_delete(SU.poll);
    ui_life_visit(NULL, 0, 0);                                   /* (already home: Welcome is long gone) */
    lv_obj_t *r = SU.root;
    SU.root = NULL;                                              /* gestures and the night clock work again */
    lv_obj_fade_out(r, 450, 0);
    lv_obj_delete_delayed(r, 500);
}

static void on_next(lv_event_t *e)
{
    (void)e;
    if (!step_ok(SU.step)) return;
    if (SU.step == ST_READY) finish();
    else go((step_t)(SU.step + 1));
}
static void on_back(lv_event_t *e)
{
    (void)e;
    if (SU.step > ST_WELCOME) go((step_t)(SU.step - 1));
}

/* ---------------------------------------------------------------- welcome */
static void build_welcome(lv_obj_t *root)
{
    SU.welcome = ui_box(root, 0, 0, UI_W, UI_H);
    /* the sunflower is Home's buddy, lent to this screen while it shows (show()) */
    lv_obj_t *h = ui_label(SU.welcome, "Say hello: tap me, hold me or give me a nudge",
                           UI_W500, 17, UI_WHITE, UI_OPA_T3);
    lv_obj_set_width(h, 360);
    lv_obj_set_style_text_align(h, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(h, FLOWER_CX - 180, STAGE_Y + 300 + 10);

    lv_obj_t *c = ui_col(SU.welcome, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(c, 470, 196);
    ui_label(c, "Hello, I'm " UI_DEVICE_NAME, UI_W600, 56, UI_WHITE, LV_OPA_COVER);
    lv_obj_t *t = wrap(c, "I watch the air in your bedroom and the weather outside, and tell you when to open a "
                          "window, take an umbrella or let some fresh air in.", UI_W500, 22, UI_OPA_T2, 640);
    lv_obj_set_style_margin_top(t, 14, 0);
    t = ui_label(c, "Four quick steps and I'm ready:", UI_W600, 20, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_margin_top(t, 34, 0);
    lv_obj_t *r = ui_row(c, 12, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_margin_top(r, 14, 0);
    for (int i = 0; i < N_STEPS; i++) {
        lv_obj_t *chip = ui_row(r, 10, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_height(chip, 44);
        lv_obj_set_style_pad_left(chip, 8, 0);
        lv_obj_set_style_pad_right(chip, 18, 0);
        lv_obj_set_style_radius(chip, 22, 0);
        lv_obj_set_style_bg_color(chip, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(chip, 20, 0);
        lv_obj_t *n = ui_row(chip, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(n, 30, 30);
        lv_obj_set_style_radius(n, 15, 0);
        lv_obj_set_style_bg_color(n, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(n, 40, 0);
        lv_obj_set_flex_align(n, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        char d[4];
        snprintf(d, sizeof(d), "%d", i + 1);
        ui_label(n, d, UI_W600, 17, UI_WHITE, LV_OPA_COVER);
        ui_label(chip, ITEM[i], UI_W600, 19, UI_WHITE, LV_OPA_COVER);
    }
    lv_obj_t *b = pill(c, true, NULL, "Let's start", NULL);
    lv_obj_set_style_margin_top(b, 44, 0);
    lv_obj_set_height(b, 60);
    lv_obj_set_style_pad_hor(b, 34, 0);
    lv_obj_set_style_radius(b, 30, 0);
    ui_tap(b, on_next, NULL);
}

/* ---------------------------------------------------------------- time */
static void time_show(void)
{
    const time_t now = platform_time();
    const bool synced = platform_time_synced();
    char b[96];
    ui_fmt_clock(now, b, sizeof(b));
    lv_label_set_text(SU.t_clock, b);
    lv_label_set_text(SU.t_ampm, ui_fmt_ampm(now));
    ui_fmt_date(now, b, sizeof(b));
    lv_label_set_text(SU.t_date, synced ? b : "");
    wifi_status_t w;
    wifi_get_status(&w);
    status_icon(SU.t_spin, SU.t_icon, synced ? RS_OK : w.connected ? RS_BUSY : RS_WARN);
    if (synced) snprintf(b, sizeof(b), "Set from %s", platform_time_server());
    else if (w.connected) snprintf(b, sizeof(b), "Asking %s for the time\xE2\x80\xA6", platform_time_server());
    else snprintf(b, sizeof(b), "The clock needs Wi-Fi. Go back a step to connect.");
    lv_label_set_text(SU.t_msg, b);

    char id[40];
    tz_cfg_load(id, sizeof(id));
    const tz_zone_t *z = tz_find(id);
    char o[16];
    bool dst = false;
    if (z) tz_fmt_offset(tz_offset_at(z->posix, now, &dst), o, sizeof(o));
    if (z) snprintf(b, sizeof(b), "%s \xC2\xB7 %s%s", z->country, o, dst ? ", summer time" : "");
    lv_label_set_text(SU.t_hint, z ? b : "Not set");
    lv_label_set_text(SU.t_city, z ? z->city : "Choose");
    const int h12 = units_get()->clock_12h;
    for (int i = 0; i < 2; i++) {
        lv_obj_set_style_bg_opa(SU.t_seg[i], i == h12 ? UI_OPA_PILL : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(SU.t_seg_txt[i], lv_color_hex(i == h12 ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(SU.t_seg_txt[i], i == h12 ? LV_OPA_COVER : UI_OPA_T2, 0);
    }
}

static void tz_changed(void) { ui_units_changed(); time_show(); }
static void on_tz(lv_event_t *e) { ui_tz_open(lv_event_get_target_obj(e), tz_changed); }
static void on_h12(lv_event_t *e)
{
    units_cfg_t u = *units_get();
    u.clock_12h = (intptr_t)lv_event_get_user_data(e) == 1;
    units_set(&u);
    units_cfg_save(&u);
    ui_units_changed();
    time_show();
}

/* a settings-style row: title + hint on the left, a control on the right */
static lv_obj_t *row(lv_obj_t *p, int32_t y, const char *title, lv_obj_t **hint)
{
    hairline(p, PAD, y, PANEL_W - 2 * PAD);
    lv_obj_t *l = ui_col(p, 4, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(l, PAD, y + 22);
    ui_label(l, title, UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    *hint = ui_label(l, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
    lv_obj_t *c = ui_row(p, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(c, 96);
    lv_obj_align(c, LV_ALIGN_TOP_RIGHT, -PAD, y);
    return c;
}

static void build_time(lv_obj_t *panel)
{
    lv_obj_t *p = SU.page[ST_TIME] = page(panel, "Time", "The clock comes from the internet; you pick the time zone");
    lv_obj_t *ck = ui_row(p, 14, LV_FLEX_ALIGN_END);
    lv_obj_set_pos(ck, PAD, 112);
    SU.t_clock = ui_label(ck, "--:--", UI_W300, 104, UI_WHITE, LV_OPA_COVER);
    SU.t_ampm = ui_label(ck, "", UI_W500, 26, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_margin_bottom(SU.t_ampm, 22, 0);
    SU.t_date = ui_label(p, "", UI_W500, 22, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(SU.t_date, PAD + 4, 244);
    lv_obj_t *st = ui_row(p, 12, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(st, PAD, 292);
    SU.t_spin = spinner(st, 22);
    SU.t_icon = ui_icon(st, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
    SU.t_msg = ui_label(st, "", UI_W500, 19, UI_WHITE, LV_OPA_COVER);

    lv_obj_t *c = row(p, 352, "Time zone", &SU.t_hint);
    lv_obj_t *b = ui_row(c, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(b, 52);
    lv_obj_set_style_pad_left(b, 24, 0);
    lv_obj_set_style_pad_right(b, 16, 0);
    lv_obj_set_style_radius(b, 26, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, 34, 0);
    lv_obj_set_ext_click_area(b, 8);
    SU.t_city = ui_label(b, "", UI_W600, 20, UI_WHITE, LV_OPA_COVER);
    ui_icon(b, &img_li_chev_22, UI_WHITE, LV_OPA_COVER);
    ui_tap(b, on_tz, NULL);

    lv_obj_t *hint;
    c = row(p, 448, "Clock", &hint);
    lv_label_set_text(hint, "How the time is shown");
    lv_obj_t *g = ui_row(c, 4, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(g, 5, 0);
    lv_obj_set_style_radius(g, 26, 0);
    lv_obj_set_style_bg_color(g, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(g, 26, 0);
    static const char *const K[2] = {"24-hour", "12-hour"};
    for (int i = 0; i < 2; i++) {
        SU.t_seg[i] = ui_row(g, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(SU.t_seg[i], 20, 0);
        lv_obj_set_style_pad_ver(SU.t_seg[i], 10, 0);
        lv_obj_set_style_radius(SU.t_seg[i], 21, 0);
        lv_obj_set_style_bg_color(SU.t_seg[i], lv_color_white(), 0);
        SU.t_seg_txt[i] = ui_label(SU.t_seg[i], K[i], UI_W600, 19, UI_WHITE, UI_OPA_T2);
        ui_tap(SU.t_seg[i], on_h12, (void *)(intptr_t)i);
    }
    hairline(p, PAD, 544, PANEL_W - 2 * PAD);
}

/* ---------------------------------------------------------------- keys */
static void keys_show(void)
{
    bool all = true;
    for (int k = 0; k < KEY_COUNT; k++) {
        const bool ok = keys_saved((key_id_t)k);
        all &= ok;
        lv_image_set_src(SU.k_icon[k], ok ? &img_li_check_24 : &img_li_alert_24);
        lv_obj_set_style_image_recolor(SU.k_icon[k], lv_color_hex(ok ? UI_GOOD : UI_WARN), 0);
        lv_obj_set_style_image_recolor_opa(SU.k_icon[k], LV_OPA_COVER, 0);
        lv_label_set_text(SU.k_state[k], ok ? "Saved" : "Missing");
    }
    lv_label_set_text(SU.k_note, all ? "The token is saved. On to the last step."
                                     : "You can go on without it and add it later in Settings > Database; "
                                       "until then the sensor pages stay empty.");
    lv_obj_set_style_text_color(SU.k_note, lv_color_hex(all ? UI_WHITE : UI_WARN), 0);
    lv_obj_set_style_text_opa(SU.k_note, all ? UI_OPA_T2 : LV_OPA_COVER, 0);
}

static void on_keys(lv_event_t *e) { ui_keys_open(lv_event_get_target_obj(e)); }

static void build_keys(lv_obj_t *panel)
{
    lv_obj_t *p = SU.page[ST_KEYS] = page(panel, "Keys", "So I can read your sensors");
    db_status_t d;
    climate_get_db_status(&d);
    static const char *const T[KEY_COUNT] = {"InfluxDB token"};
    const lv_image_dsc_t *const IC[KEY_COUNT] = {&img_li_db_22};
    char sub[KEY_COUNT][160];
    snprintf(sub[0], sizeof(sub[0]), "Reads the bedroom and station sensors from %s", d.url);
    for (int k = 0; k < KEY_COUNT; k++) {
        const int32_t y = 112 + k * 100;
        if (k) hairline(p, PAD, y, PANEL_W - 2 * PAD);
        lv_obj_t *dot = ui_row(p, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(dot, 48, 48);
        lv_obj_set_pos(dot, PAD, y + 24);
        lv_obj_set_style_radius(dot, 24, 0);
        lv_obj_set_style_bg_color(dot, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(dot, 24, 0);
        lv_obj_set_flex_align(dot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ui_icon(dot, IC[k], UI_WHITE, LV_OPA_COVER);
        lv_obj_t *l = ui_col(p, 4, LV_FLEX_ALIGN_START);
        lv_obj_set_pos(l, PAD + 66, y + 22);
        ui_label(l, T[k], UI_W600, 22, UI_WHITE, LV_OPA_COVER);
        lv_obj_t *s = ui_label(l, sub[k], UI_W500, 17, UI_WHITE, UI_OPA_T2);
        if (k == 0) SU.k_server = s;
        lv_obj_t *chip = ui_row(p, 8, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_height(chip, 44);
        lv_obj_set_style_pad_left(chip, 12, 0);
        lv_obj_set_style_pad_right(chip, 18, 0);
        lv_obj_set_style_radius(chip, 22, 0);
        lv_obj_set_style_bg_color(chip, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(chip, 20, 0);
        lv_obj_align(chip, LV_ALIGN_TOP_RIGHT, -PAD, y + 26);
        SU.k_icon[k] = ui_icon(chip, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
        SU.k_state[k] = ui_label(chip, "", UI_W600, 18, UI_WHITE, LV_OPA_COVER);
    }
    hairline(p, PAD, 312, PANEL_W - 2 * PAD);
    char t[200];
    snprintf(t, sizeof(t), "The token is long, so it is not typed here. Put %s on an SD card (I load it when I "
                           "start), or send it from your phone.", keys_sd_path());
    lv_obj_t *w = wrap(p, t, UI_W500, 19, UI_OPA_T2, PANEL_W - 2 * PAD);
    lv_obj_set_pos(w, PAD, 336);
    lv_obj_t *b = pill(p, true, &img_li_lock_18, "Add the token", NULL);
    lv_obj_set_pos(b, PAD, 420);
    ui_tap(b, on_keys, NULL);
    SU.k_note = wrap(p, "", UI_W500, 18, UI_OPA_T2, PANEL_W - 2 * PAD);
    lv_obj_set_pos(SU.k_note, PAD, 500);
}

/* ---------------------------------------------------------------- getting ready */
static void kick_cb(esp_err_t err, void *user) { (void)err; (void)user; }   /* data task: nothing to do */

static void set_row(row_t r, rs_t s, const char *msg)
{
    SU.rs[r] = s;
    status_icon(SU.r_spin[r], SU.r_icon[r], s);
    lv_label_set_text(SU.r_msg[r], msg);
    lv_obj_set_style_text_color(SU.r_msg[r], lv_color_hex(s == RS_WARN ? UI_WARN : UI_WHITE), 0);
    lv_obj_set_style_text_opa(SU.r_msg[r], s == RS_WARN ? LV_OPA_COVER : UI_OPA_T2, 0);
    lv_obj_set_style_text_opa(SU.r_title[r], s == RS_WAIT ? UI_OPA_T2 : LV_OPA_COVER, 0);
}

static void ready_show(void)
{
    char b[160], hm[16];
    const bool late = lv_tick_elaps(SU.r_t0) > GIVE_UP_S * 1000u;
    wifi_status_t w;
    wifi_get_status(&w);
    if (w.connected) { snprintf(b, sizeof(b), "Connected to %s", w.ssid); set_row(R_WIFI, RS_OK, b); }
    else set_row(R_WIFI, RS_WARN, "Not connected. Go back to the Wi-Fi step.");

    const bool synced = platform_time_synced();
    ui_fmt_hm(platform_time(), hm, sizeof(hm));
    if (synced) { snprintf(b, sizeof(b), "Set from %s, %s", platform_time_server(), hm); set_row(R_CLOCK, RS_OK, b); }
    else if (w.connected) { snprintf(b, sizeof(b), "Asking %s for the time\xE2\x80\xA6", platform_time_server()); set_row(R_CLOCK, RS_BUSY, b); }
    else set_row(R_CLOCK, RS_WAIT, "Waiting for Wi-Fi");

    /* the first poll as soon as there is a network and a clock, not at the next interval */
    if (!SU.kicked && w.connected && synced) { SU.kicked = true; climate_refresh(kick_cb, NULL); }

    /* database: connecting > connected, reading > the first readings in */
    db_status_t d;
    climate_get_db_status(&d);
    live_snapshot_t lv;
    climate_get_live(&lv);
    const bool bed = lv.t[M_IN_CO2] || lv.t[M_IN_TEMP], st = lv.t[M_OUT_TEMP] != 0;
    if (!keys_saved(KEY_INFLUX)) set_row(R_DB, RS_WARN, "No token. Add it in the Keys step, or later in Settings.");
    else if (!w.connected || !synced) set_row(R_DB, RS_WAIT, "Waiting for Wi-Fi and the clock");
    else if (bed || st) {
        if (bed && st) snprintf(b, sizeof(b), "Bedroom and weather station readings in");
        else snprintf(b, sizeof(b), "%s readings in; no %s readings yet", bed ? "Bedroom" : "Weather station", bed ? "station" : "bedroom");
        set_row(R_DB, bed && st ? RS_OK : RS_WARN, b);
    } else if (d.connected) {
        set_row(R_DB, late ? RS_WARN : RS_BUSY, late ? "Connected, but no readings yet. I keep asking."
                                                     : "Connected. Reading the sensors\xE2\x80\xA6");
    } else if (d.last_error[0] && late) {
        set_row(R_DB, RS_WARN, d.last_error);
    } else {
        snprintf(b, sizeof(b), "Connecting to %s\xE2\x80\xA6", d.url);
        set_row(R_DB, RS_BUSY, b);
    }

    /* forecast */
    wx_status_t ws;
    weather_get_status(&ws);
    if (!ws.place_set) set_row(R_OWM, RS_WARN, "No place chosen. Go back to the Location step.");
    else if (!w.connected || !synced) set_row(R_OWM, RS_WAIT, "Waiting for Wi-Fi and the clock");
    else if (ws.last_ok) {
        static wx_snapshot_t wx;                                  /* ~2 kB: not on the stack */
        weather_get(&wx);
        if (wx.place[0]) snprintf(b, sizeof(b), "Forecast for %s in", wx.place);
        else snprintf(b, sizeof(b), "Forecast in");
        set_row(R_OWM, RS_OK, b);
    } else {
        if (late && ws.last_error[0]) snprintf(b, sizeof(b), "%s", ws.last_error);
        else if (late) snprintf(b, sizeof(b), "No answer from %s yet. I keep asking.", ws.provider);
        else snprintf(b, sizeof(b), "Asking %s for the forecast\xE2\x80\xA6", ws.provider);
        set_row(R_OWM, late ? RS_WARN : RS_BUSY, b);
    }

    /* pages: built once both sources have settled (answered, or given up on for now) */
    const bool settled = SU.rs[R_DB] >= RS_OK && SU.rs[R_OWM] >= RS_OK && SU.rs[R_WIFI] == RS_OK && SU.rs[R_CLOCK] == RS_OK;
    if (!settled) { SU.pages_t0 = 0; SU.pages_done = false; set_row(R_PAGES, RS_WAIT, "Waiting for the first readings"); }
    else if (!SU.pages_t0) { SU.pages_t0 = lv_tick_get(); ui_reload(); set_row(R_PAGES, RS_BUSY, "Getting the pages ready\xE2\x80\xA6"); }
    else if (!SU.pages_done && lv_tick_elaps(SU.pages_t0) >= PAGES_MS) {
        SU.pages_done = true;
        ui_reload();
        set_row(R_PAGES, RS_OK, "Home, Forecast, Outside and Bedroom are ready");
    }

    /* footer: what is going on, in one line */
    bool gaps = false;
    for (int r = 0; r < R_COUNT; r++) gaps |= SU.rs[r] == RS_WARN;
    lv_obj_set_hidden(SU.f_spin, SU.pages_done);
    lv_obj_set_hidden(SU.f_icon, !SU.pages_done);
    if (SU.pages_done) {
        lv_image_set_src(SU.f_icon, gaps ? &img_li_alert_24 : &img_li_check_24);
        lv_obj_set_style_image_recolor(SU.f_icon, lv_color_hex(gaps ? UI_WARN : UI_GOOD), 0);
    }
    lv_label_set_text(SU.f_txt, !SU.pages_done ? "Working on it. This takes a few seconds."
                              : gaps ? "Ready, with gaps. The pages fill in once the amber items are sorted."
                                     : "All set. Tap Show Home.");
}

static void build_ready(lv_obj_t *panel)
{
    lv_obj_t *p = SU.page[ST_READY] = page(panel, "Getting ready", "Fetching the first readings. Here is what is going on.");
    for (int r = 0; r < R_COUNT; r++) {
        const int32_t y = 116 + r * 84;
        lv_obj_t *slot = ui_box(p, PAD, y + 4, 28, 28);
        SU.r_spin[r] = spinner(slot, 24);
        lv_obj_center(SU.r_spin[r]);
        SU.r_icon[r] = ui_icon(slot, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
        lv_obj_center(SU.r_icon[r]);
        lv_obj_t *c = ui_col(p, 4, LV_FLEX_ALIGN_START);
        lv_obj_set_pos(c, PAD + 48, y);
        SU.r_title[r] = ui_label(c, ROW_TITLE[r], UI_W600, 21, UI_WHITE, LV_OPA_COVER);
        SU.r_msg[r] = ui_label(c, "", UI_W500, 18, UI_WHITE, UI_OPA_T2);
        lv_obj_set_width(SU.r_msg[r], PANEL_W - 2 * PAD - 48);
        lv_label_set_long_mode(SU.r_msg[r], LV_LABEL_LONG_MODE_DOTS);
    }
    hairline(p, PAD, 548, PANEL_W - 2 * PAD);
    lv_obj_t *f = ui_row(p, 12, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(f, PAD, 576);
    SU.f_spin = spinner(f, 22);
    SU.f_icon = ui_icon(f, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
    SU.f_txt = ui_label(f, "", UI_W600, 19, UI_WHITE, LV_OPA_COVER);
}

/* ---------------------------------------------------------------- frame */
static bool step_ok(step_t s)
{
    wifi_status_t w;
    switch (s) {
    case ST_WIFI: wifi_get_status(&w); return w.connected;
    case ST_TIME: return platform_time_synced();
    case ST_LOC: return location_cfg_load(NULL);
    case ST_READY: return SU.pages_done;
    default: return true;                                        /* Welcome, Keys (they can come later) */
    }
}

static void nav_show(void)
{
    const bool ok = step_ok(SU.step);
    ui_dim(SU.next, !ok);
    bool gaps = false;
    for (int r = 0; r < R_COUNT; r++) gaps |= SU.rs[r] == RS_WARN;
    lv_label_set_text(SU.next_txt, SU.step == ST_READY ? (gaps ? "Continue" : "Show Home") : "Next");
    for (int i = 0; i < N_ITEMS; i++) {
        const int st = i + 1;                                     /* item i is step i + 1 */
        const bool cur = st == (int)SU.step, done = st < (int)SU.step;
        lv_obj_set_style_bg_opa(SU.item[i], cur ? UI_OPA_PILL : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(SU.item_txt[i], lv_color_hex(cur ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(SU.item_txt[i], cur || done ? LV_OPA_COVER : UI_OPA_T2, 0);
        lv_obj_set_style_text_color(SU.item_sub[i], lv_color_hex(cur ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(SU.item_sub[i], cur ? 170 : UI_OPA_T3, 0);
        lv_obj_set_hidden(SU.item_chk[i], !done);
        lv_obj_set_hidden(lv_obj_get_parent(SU.item_num[i]), done);
        lv_obj_set_style_bg_color(lv_obj_get_parent(SU.item_num[i]), lv_color_hex(cur ? NAVY_TXT : UI_WHITE), 0);
        lv_obj_set_style_bg_opa(lv_obj_get_parent(SU.item_num[i]), cur ? 40 : 30, 0);
        lv_obj_set_style_text_color(SU.item_num[i], lv_color_hex(cur ? NAVY_TXT : UI_WHITE), 0);
    }
    if (SU.step >= ST_WIFI && SU.step <= ST_KEYS) lv_label_set_text_fmt(SU.step_lbl, "Step %d of %d", (int)SU.step, N_STEPS);
    else lv_label_set_text(SU.step_lbl, "Almost there");
}

static void show(void)
{
    ui_life_visit(SU.step == ST_WELCOME ? SU.welcome : NULL, STAGE_X, STAGE_Y);   /* only Welcome has it */
    lv_obj_set_hidden(SU.welcome, SU.step != ST_WELCOME);
    lv_obj_set_hidden(SU.main, SU.step == ST_WELCOME);
    for (int s = ST_TIME; s < ST_COUNT; s++) if (SU.page[s]) lv_obj_set_hidden(SU.page[s], s != (int)SU.step);
    if (SU.step == ST_TIME) time_show();
    if (SU.step == ST_KEYS) keys_show();
    if (SU.step == ST_READY) ready_show();
    nav_show();
}

static void poll_cb(lv_timer_t *t)
{
    (void)t;
    if (SU.step == ST_TIME) time_show();
    else if (SU.step == ST_KEYS) keys_show();
    else if (SU.step == ST_READY) ready_show();
    nav_show();
}

void ui_setup_create(lv_obj_t *scr)
{
    SU.root = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_clickable(SU.root, true);                           /* nothing underneath */
    lv_obj_t *bg = lv_image_create(SU.root);                       /* the data screens' navy */
    lv_image_set_src(bg, ui_data_bg());
    ui_cover(bg);
    {
        static lv_draw_buf_t *data_bg;
        data_bg = ui_data_bg();
        ui_glass_root(SU.root, &data_bg);                          /* its cards: tinted glass */
    }

    build_welcome(SU.root);

    SU.main = ui_box(SU.root, 0, 0, UI_W, UI_H);
    lv_obj_t *brand = ui_row(SU.main, 12, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(brand, LIST_X + 8, 28);
    ui_icon(brand, &img_li_leaf_34, UI_GOOD, LV_OPA_COVER);
    ui_label(brand, UI_DEVICE_NAME, UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    SU.step_lbl = ui_label(SU.main, "", UI_W500, 20, UI_WHITE, UI_OPA_T2);
    lv_obj_align(SU.step_lbl, LV_ALIGN_TOP_RIGHT, -40, 38);

    lv_obj_t *list = ui_card(SU.main, LIST_X, CARD_Y, LIST_W, CARD_H, OPA_CARD, UI_RADIUS);
    lv_obj_t *col = ui_col(list, 8, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, 14, 14);
    for (int i = 0; i < N_ITEMS; i++) {
        lv_obj_t *it = ui_row(col, 14, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(it, LIST_W - 28, 74);
        lv_obj_set_style_pad_left(it, 16, 0);
        lv_obj_set_style_radius(it, 37, 0);
        lv_obj_set_style_bg_color(it, lv_color_white(), 0);
        lv_obj_t *n = ui_row(it, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(n, 34, 34);
        lv_obj_set_style_radius(n, 17, 0);
        lv_obj_set_flex_align(n, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        char d[4];
        snprintf(d, sizeof(d), "%d", i + 1);
        SU.item_num[i] = ui_label(n, i == N_ITEMS - 1 ? "\xE2\x80\xA2" : d, UI_W600, 18, UI_WHITE, LV_OPA_COVER);
        SU.item_chk[i] = ui_icon(it, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
        lv_obj_set_style_margin_hor(SU.item_chk[i], 5, 0);
        lv_obj_t *tc = ui_col(it, 0, LV_FLEX_ALIGN_START);
        SU.item_txt[i] = ui_label(tc, ITEM[i], UI_W600, 20, UI_WHITE, LV_OPA_COVER);
        SU.item_sub[i] = ui_label(tc, ITEM_SUB[i], UI_W500, 16, UI_WHITE, UI_OPA_T3);
        SU.item[i] = it;
    }
    SU.back = pill(list, false, NULL, "Back", NULL);
    lv_obj_align(SU.back, LV_ALIGN_BOTTOM_LEFT, 18, -20);
    ui_tap(SU.back, on_back, NULL);
    SU.next = pill(list, true, NULL, "Next", &SU.next_txt);
    lv_obj_align(SU.next, LV_ALIGN_BOTTOM_RIGHT, -18, -20);
    ui_tap(SU.next, on_next, NULL);

    SU.panel = ui_card(SU.main, PANEL_X, CARD_Y, PANEL_W, CARD_H, OPA_CARD, UI_RADIUS);
    build_time(SU.panel);
    build_keys(SU.panel);
    build_ready(SU.panel);

    SU.poll = lv_timer_create(poll_cb, POLL_MS, NULL);
    SU.borrowed = -1;
    SU.step = ST_WELCOME;
    const char *d = ui_env("UI_SETUP_STEP");                     /* debug: UI_SETUP_STEP=0..4 */
    if (d && atoi(d) > 0 && atoi(d) < ST_COUNT) for (int s = 1; s <= atoi(d); s++) go((step_t)s);
    else show();
}
