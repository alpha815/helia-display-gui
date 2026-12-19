/*
 * ui_settings_keys.c  -  Settings > Database > Keys
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "platform_hooks.h"
#include <stdio.h>
#include <string.h>

#define NAVY_TXT 0x1B2A4A
#define CARD_W 1000
#define CARD_H 620
#define PAD 40
#define COL2_X 640
#define QR_BOX 248
#define QR_PX 216
#define POLL_MS 200

typedef enum { PH_IDLE, PH_OPEN, PH_RECEIVED } phone_st_t;

/* handed over from the firmware's tasks: callbacks only copy and raise a flag */
static struct {
    int sd_flag, portal_flag;
    keys_sd_result_t sd_res;
    uint8_t sd_mask, portal_mask;
    keys_portal_ev_t portal_ev;
} H;

static struct {
    lv_obj_t *root;
    lv_obj_t *k_icon[KEY_COUNT], *k_state[KEY_COUNT];
    /* phone */
    phone_st_t ph;
    uint32_t ph_t0, ph_open_ms;
    lv_obj_t *ph_idle, *ph_msg, *ph_open, *qr, *url, *code, *left, *wait_spin, *wait_txt, *wait_icon;
    /* sd */
    bool sd_busy;
    lv_obj_t *sd_btn, *sd_spin, *sd_txt, *sd_msg;
    lv_timer_t *poll;
} K;

/* ---------------------------------------------------------------- small widgets */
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

static lv_obj_t *wrap_label(lv_obj_t *p, const char *t, int32_t px, uint32_t rgb, lv_opa_t opa, int32_t w)
{
    lv_obj_t *l = ui_label(p, t, UI_W500, px, rgb, opa);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return l;
}

static void msg(lv_obj_t *l, const char *t, uint32_t rgb)
{
    lv_label_set_text(l, t);
    lv_obj_set_style_text_color(l, lv_color_hex(rgb), 0);
    lv_obj_set_style_text_opa(l, rgb == UI_WHITE ? UI_OPA_T2 : LV_OPA_COVER, 0);
}

/* "InfluxDB token" (and any others) from a mask */
static void key_names(uint8_t mask, char *b, size_t n)
{
    static const char *const NAME[KEY_COUNT] = {"InfluxDB token"};
    b[0] = 0;
    for (int k = 0, i = 0; k < KEY_COUNT; k++)
        if (mask & (1u << k)) {
            size_t l = strlen(b);
            snprintf(b + l, n - l, "%s%s", i++ ? " and " : "", NAME[k]);
        }
}

/* ---------------------------------------------------------------- key status */
static void keys_show(void)
{
    for (int k = 0; k < KEY_COUNT; k++) {
        const bool ok = keys_saved((key_id_t)k);
        lv_image_set_src(K.k_icon[k], ok ? &img_li_check_24 : &img_li_alert_24);
        lv_obj_set_style_image_recolor(K.k_icon[k], lv_color_hex(ok ? UI_GOOD : UI_WARN), 0);
        lv_label_set_text(K.k_state[k], ok ? "Saved" : "Missing");
    }
}

/* ---------------------------------------------------------------- poll */
static void poll_update(void)
{
    if (K.ph == PH_OPEN || K.sd_busy) lv_timer_resume(K.poll);
    else lv_timer_pause(K.poll);
}

/* ---------------------------------------------------------------- phone */
static void phone_show(void)
{
    lv_obj_set_hidden(K.ph_idle, K.ph != PH_IDLE);
    lv_obj_set_hidden(K.ph_open, K.ph == PH_IDLE);
    const bool rx = K.ph == PH_RECEIVED;
    lv_obj_set_hidden(K.wait_spin, rx);
    lv_obj_set_hidden(K.wait_icon, !rx);
    lv_obj_set_hidden(K.left, rx);
}

static void left_show(void)
{
    const uint32_t el = lv_tick_elaps(K.ph_t0);
    const uint32_t s = el >= K.ph_open_ms ? 0 : (K.ph_open_ms - el + 999) / 1000;
    lv_label_set_text_fmt(K.left, "Open for %u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

static void portal_cb(keys_portal_ev_t ev, uint8_t mask, void *user)      /* firmware task */
{
    (void)user;
    H.portal_ev = ev;
    H.portal_mask = mask;
    __atomic_store_n(&H.portal_flag, 1, __ATOMIC_RELEASE);
}

static void on_show_qr(lv_event_t *e)
{
    (void)e;
    keys_portal_t p;
    memset(&p, 0, sizeof(p));
    if (keys_portal_start(&p, portal_cb, NULL) != ESP_OK) {
        msg(K.ph_msg, "The page needs Wi-Fi. Connect under Wi-Fi first.", UI_WARN);
        return;
    }
    lv_qrcode_update(K.qr, p.qr, (uint32_t)strlen(p.qr));
    lv_label_set_text(K.url, p.url);
    lv_label_set_text(K.code, p.code);
    K.ph = PH_OPEN;
    K.ph_t0 = lv_tick_get();
    K.ph_open_ms = (uint32_t)(p.open_s ? p.open_s : 300) * 1000;
    lv_label_set_text(K.wait_txt, "Waiting for the token\xE2\x80\xA6");
    msg(K.ph_msg, "", UI_WHITE);
    left_show();
    phone_show();
    poll_update();
}

static void phone_close(const char *why)
{
    if (K.ph == PH_OPEN) keys_portal_stop();
    K.ph = PH_IDLE;
    msg(K.ph_msg, why ? why : "", UI_WHITE);
    phone_show();
    poll_update();
}
static void on_close_qr(lv_event_t *e) { (void)e; phone_close(NULL); }

/* ---------------------------------------------------------------- sd card */
static void sd_cb(keys_sd_result_t res, uint8_t mask, void *user)          /* firmware task */
{
    (void)user;
    H.sd_res = res;
    H.sd_mask = mask;
    __atomic_store_n(&H.sd_flag, 1, __ATOMIC_RELEASE);
}

static void sd_btn_show(void)
{
    lv_obj_set_hidden(K.sd_spin, !K.sd_busy);
    lv_label_set_text(K.sd_txt, K.sd_busy ? "Loading\xE2\x80\xA6" : "Load from SD card");
}

static void on_sd(lv_event_t *e)
{
    (void)e;
    if (K.sd_busy) return;
    K.sd_busy = true;
    msg(K.sd_msg, "", UI_WHITE);
    sd_btn_show();
    poll_update();
    if (keys_sd_import(sd_cb, NULL) != ESP_OK) sd_cb(KEYS_SD_NO_CARD, 0, NULL);
}

static void sd_end(keys_sd_result_t r, uint8_t mask)
{
    char b[96], names[64];
    K.sd_busy = false;
    sd_btn_show();
    if (r == KEYS_SD_OK) {
        key_names(mask, names, sizeof(names));
        snprintf(b, sizeof(b), "Loaded the %s.", names);
        msg(K.sd_msg, b, UI_GOOD);
        keys_show();
        ui_refresh_now();                                   /* try them at once */
    } else if (r == KEYS_SD_NO_CARD) msg(K.sd_msg, "No SD card found.", UI_WARN);
    else if (r == KEYS_SD_NO_FILE) {
        snprintf(b, sizeof(b), "No %s on the card.", keys_sd_path());
        msg(K.sd_msg, b, UI_WARN);
    } else {
        snprintf(b, sizeof(b), "%s has no valid key.", keys_sd_path());
        msg(K.sd_msg, b, UI_WARN);
    }
    poll_update();
}

/* ---------------------------------------------------------------- the timer */
static void poll_cb(lv_timer_t *t)
{
    (void)t;
    if (__atomic_load_n(&H.sd_flag, __ATOMIC_ACQUIRE)) {
        H.sd_flag = 0;
        if (K.sd_busy) sd_end(H.sd_res, H.sd_mask);
    }
    if (__atomic_load_n(&H.portal_flag, __ATOMIC_ACQUIRE)) {
        H.portal_flag = 0;
        if (K.ph == PH_OPEN && H.portal_ev == KEYS_PORTAL_RECEIVED) {
            char names[64], b[96];
            key_names(H.portal_mask, names, sizeof(names));
            snprintf(b, sizeof(b), "Received the %s.", names);
            lv_label_set_text(K.wait_txt, b);
            K.ph = PH_RECEIVED;                             /* the firmware closed the page */
            phone_show();
            keys_show();
            ui_refresh_now();
        } else if (K.ph == PH_OPEN) phone_close("The page closed. Show the QR code again to retry.");
    }
    if (K.ph == PH_OPEN) {
        if (lv_tick_elaps(K.ph_t0) >= K.ph_open_ms) phone_close("The page closed. Show the QR code again to retry.");
        else left_show();
    }
    poll_update();
}

/* ---------------------------------------------------------------- open / close */
static void on_done(lv_event_t *e)
{
    (void)e;
    phone_close(NULL);
    msg(K.sd_msg, "", UI_WHITE);
    lv_obj_set_hidden(K.root, true);
}

static void build(lv_obj_t *scr)
{
    K.root = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_style_bg_color(K.root, lv_color_hex(0x0B1430), 0);
    lv_obj_set_style_bg_opa(K.root, LV_OPA_COVER, 0);      /* opaque: the page under it is not drawn */
    lv_obj_set_clickable(K.root, true);                                 /* nothing underneath */

    lv_obj_t *c = ui_card(K.root, (UI_W - CARD_W) / 2, (UI_H - CARD_H) / 2, CARD_W, CARD_H, LV_OPA_COVER, UI_RADIUS);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x202A46), 0);

    lv_obj_t *t = ui_label(c, "Keys", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, PAD, 32);
    t = ui_label(c, "For the database. Add the token one of two ways.", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(t, PAD, 76);

    /* which keys the display has */
    static const char *const KN[KEY_COUNT] = {"InfluxDB token"};
    lv_obj_t *kr = ui_row(c, 14, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(kr, PAD, 118);
    for (int k = 0; k < KEY_COUNT; k++) {
        lv_obj_t *chip = ui_row(kr, 10, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_height(chip, 44);
        lv_obj_set_style_pad_left(chip, 14, 0);
        lv_obj_set_style_pad_right(chip, 18, 0);
        lv_obj_set_style_radius(chip, 22, 0);
        lv_obj_set_style_bg_color(chip, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(chip, 20, 0);
        K.k_icon[k] = ui_icon(chip, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
        ui_label(chip, KN[k], UI_W600, 18, UI_WHITE, LV_OPA_COVER);
        K.k_state[k] = ui_label(chip, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
    }

    lv_obj_t *hr = ui_card(c, PAD, 186, CARD_W - 2 * PAD, 1, 38, 0);
    lv_obj_set_style_bg_color(hr, lv_color_white(), 0);
    hr = ui_card(c, COL2_X - 24, 210, 1, 320, 38, 0);
    lv_obj_set_style_bg_color(hr, lv_color_white(), 0);

    /* left: from the phone */
    t = ui_label(c, "From your phone", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, PAD, 210);
    K.ph_idle = ui_col(c, 16, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(K.ph_idle, PAD, 246);
    wrap_label(K.ph_idle, "Shows a QR code for a page on this display. Open it on your phone, paste the token "
                          "and enter the code shown here. The page stays open for a few minutes.",
               17, UI_WHITE, UI_OPA_T2, COL2_X - 24 - PAD - 32);
    lv_obj_t *b = pill(K.ph_idle, true, NULL, "Show QR code", NULL);
    ui_tap(b, on_show_qr, NULL);
    K.ph_msg = wrap_label(K.ph_idle, "", 17, UI_WHITE, UI_OPA_T2, COL2_X - 24 - PAD - 32);

    K.ph_open = ui_box(c, PAD, 250, COL2_X - 24 - PAD - 16, QR_BOX + 20);
    lv_obj_t *qb = ui_card(K.ph_open, 0, 0, QR_BOX, QR_BOX, LV_OPA_COVER, 18);   /* white: the quiet zone */
    K.qr = lv_qrcode_create(qb);
    lv_qrcode_set_size(K.qr, QR_PX);
    lv_qrcode_set_dark_color(K.qr, lv_color_hex(0x0B1430));
    lv_qrcode_set_light_color(K.qr, lv_color_white());
    lv_obj_center(K.qr);
    lv_obj_t *info = ui_col(K.ph_open, 4, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(info, QR_BOX + 28, 0);
    ui_label(info, "Scan, or open", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    K.url = ui_label(info, "", UI_W600, 20, UI_WHITE, LV_OPA_COVER);
    lv_obj_t *ck = ui_label(info, "Code", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_margin_top(ck, 12, 0);
    K.code = ui_label(info, "", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_style_text_letter_space(K.code, 2, 0);
    K.left = ui_label(info, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_t *wr = ui_row(info, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_margin_top(wr, 14, 0);
    K.wait_spin = spinner(wr, 20, UI_WHITE);
    K.wait_icon = ui_icon(wr, &img_li_check_24, UI_GOOD, LV_OPA_COVER);
    K.wait_txt = wrap_label(wr, "", 17, UI_WHITE, LV_OPA_COVER, 230);
    b = pill(K.ph_open, false, NULL, "Close", NULL);
    lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    ui_tap(b, on_close_qr, NULL);

    /* right: from an SD card */
    const int32_t w2 = CARD_W - PAD - COL2_X;
    t = ui_label(c, "From an SD card", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(t, COL2_X, 210);
    lv_obj_t *sc = ui_col(c, 16, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(sc, COL2_X, 246);
    char hint[160];
    snprintf(hint, sizeof(hint), "Put %s in the card's top folder. The display loads it by itself when it "
                                 "starts, then deletes it. To load it now:", keys_sd_path());
    wrap_label(sc, hint, 17, UI_WHITE, UI_OPA_T2, w2);
    K.sd_btn = pill(sc, false, NULL, "", &K.sd_txt);
    K.sd_spin = spinner(K.sd_btn, 20, UI_WHITE);
    lv_obj_move_to_index(K.sd_spin, 0);
    ui_tap(K.sd_btn, on_sd, NULL);
    K.sd_msg = wrap_label(sc, "", 17, UI_WHITE, UI_OPA_T2, w2);

    b = pill(c, true, NULL, "Done", NULL);
    lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, -PAD, -32);
    ui_tap(b, on_done, NULL);

    K.poll = lv_timer_create(poll_cb, POLL_MS, NULL);
    lv_timer_pause(K.poll);
}

void ui_keys_open(lv_obj_t *from)
{
    if (!K.root) build(lv_obj_get_screen(from));
    keys_show();
    phone_show();
    sd_btn_show();
    lv_obj_set_hidden(K.root, false);
    lv_obj_move_foreground(K.root);
}
