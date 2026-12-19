/*
 * ui_settings_wifi.c  -  Settings > Wi-Fi
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_comp.h"
#include "platform_hooks.h"
#include <stdio.h>
#include <string.h>

#define MAX_RAW 40
#define MAX_AP 24
#define SCAN_TIMEOUT_MS 15000
#define CONNECT_TIMEOUT_MS 30000
#define POLL_MS 100
#define FORGET_ARM_MS 3000
#define PASS_MIN 8                      /* WPA2/WPA3 personal */
#define PASS_MAX 63
#define NAVY_TXT 0x1B2A4A
#define LIST_ROW_H 62
#define KB_H 392
#define SHEET_W 800

typedef enum { SC_IDLE, SC_BUSY, SC_DONE, SC_FAIL } scan_st_t;

/* handed over from the Wi-Fi task (written there, read here after the flag) */
static struct {
    wifi_ap_t raw[MAX_RAW];
    int raw_n, scan_gen;
    int scan_flag;
    wifi_result_t res;
    int conn_gen;
    int conn_flag;
} H;

static struct {
    int32_t pad, w;
    /* status */
    lv_obj_t *st_icon, *st_title, *st_k1, *st_v1, *st_k2, *st_v2, *forget, *forget_txt;
    bool forget_armed;
    uint32_t forget_t;
    /* scan */
    lv_obj_t *scan_btn, *scan_icon, *scan_spin, *scan_txt, *list, *empty;
    scan_st_t scan;
    uint32_t scan_t0;
    int gen;
    wifi_ap_t ap[MAX_AP];
    int n;
    lv_obj_t *row[MAX_AP], *row_note[MAX_AP], *row_rssi[MAX_AP], *row_spin[MAX_AP];
    /* connect */
    int busy;                           /* the row being connected, -1 none */
    int fail;                           /* the open network that last failed, -1 none */
    bool connecting;
    uint32_t conn_t0;
    /* password sheet */
    lv_obj_t *sheet, *sh_title, *ta, *eye, *msg, *cancel, *join, *join_txt, *join_spin, *kb;
    int sheet_ap;
    lv_timer_t *poll;
} W = {.busy = -1, .fail = -1, .sheet_ap = -1};

static void rows_mark(void);
static void sheet_close(void);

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

/* a pill button: glass (white text) or solid (white, navy text) */
static lv_obj_t *pill(lv_obj_t *parent, bool solid, lv_obj_t **txt, const char *text)
{
    lv_obj_t *b = ui_row(parent, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(b, 52);
    lv_obj_set_style_pad_hor(b, 24, 0);
    lv_obj_set_style_radius(b, 26, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, solid ? UI_OPA_PILL : 34, 0);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(b, 8);
    *txt = ui_label(b, text, UI_W600, 20, solid ? NAVY_TXT : UI_WHITE, LV_OPA_COVER);
    return b;
}

static void rssi_text(char *b, size_t n, int rssi) { snprintf(b, n, "%d dBm", rssi); }

/* ---------------------------------------------------------------- poll (results, timeouts) */
static void poll_update(void)
{
    const bool need = W.scan == SC_BUSY || W.connecting || W.forget_armed;
    if (need) lv_timer_resume(W.poll);
    else lv_timer_pause(W.poll);
}

/* ---------------------------------------------------------------- status */
static void status_show(void)
{
    wifi_status_t s;
    wifi_get_status(&s);
    lv_image_set_src(W.st_icon, ui_wifi_glyph(s.connected, s.rssi, false));
    lv_obj_set_hidden(W.forget, !s.connected);
    lv_obj_set_hidden(W.st_v1, !s.connected);
    lv_obj_set_hidden(W.st_k2, !s.connected);
    lv_obj_set_hidden(W.st_v2, !s.connected);
    if (s.connected) {
        char b[48];
        lv_label_set_text(W.st_title, s.ssid);
        lv_label_set_text(W.st_k1, "IP address");
        lv_label_set_text(W.st_v1, s.ip);
        lv_label_set_text(W.st_k2, "Signal");
        snprintf(b, sizeof(b), "%d dBm, %s", s.rssi, ui_wifi_word(s.rssi));
        lv_label_set_text(W.st_v2, b);
    } else {
        lv_label_set_text(W.st_title, "Not connected");
        lv_label_set_text(W.st_k1, "Pick a network below to connect");
    }
}

static void forget_arm(bool on)
{
    W.forget_armed = on;
    W.forget_t = lv_tick_get();
    lv_obj_set_style_bg_color(W.forget, lv_color_hex(on ? UI_WARN : UI_WHITE), 0);
    lv_obj_set_style_bg_opa(W.forget, on ? LV_OPA_COVER : 34, 0);
    lv_obj_set_style_text_color(W.forget_txt, lv_color_hex(on ? NAVY_TXT : UI_WHITE), 0);
    lv_label_set_text(W.forget_txt, on ? "Tap again to forget" : "Forget");
    poll_update();
}

static void on_forget(lv_event_t *e)
{
    (void)e;
    if (W.connecting) return;
    if (!W.forget_armed) { forget_arm(true); return; }
    forget_arm(false);
    wifi_forget();
    status_show();
    ui_wifi_status_update();
    rows_mark();
}

/* ---------------------------------------------------------------- list */
static void scan_btn_show(void)
{
    const bool busy = W.scan == SC_BUSY;
    lv_obj_set_hidden(W.scan_icon, busy);
    lv_obj_set_hidden(W.scan_spin, !busy);
    lv_label_set_text(W.scan_txt, busy ? "Scanning\xE2\x80\xA6" : "Scan");
    ui_dim(W.scan_btn, W.connecting);                  /* busy: the offline look, no container opacity */
}

static void empty_show(void)
{
    const char *t = NULL;
    if (W.n == 0) {
        if (W.scan == SC_BUSY) t = "Looking for networks\xE2\x80\xA6";
        else if (W.scan == SC_FAIL) t = "Couldn't scan. Tap Scan to try again.";
        else if (W.scan == SC_DONE) t = "No networks found. Tap Scan to try again.";
        else t = "Tap Scan to look for networks.";
    }
    lv_obj_set_hidden(W.empty, !t);
    if (t) lv_label_set_text(W.empty, t);
}

/* each row's right side: "Connected" / "Connecting..." / "Couldn't connect", spinner or dBm */
static void rows_mark(void)
{
    wifi_status_t s;
    wifi_get_status(&s);
    for (int i = 0; i < W.n; i++) {
        const bool cur = s.connected && !strcmp(s.ssid, W.ap[i].ssid);
        const bool busy = W.busy == i;
        const char *note = busy ? "Connecting\xE2\x80\xA6" : cur ? "Connected" : W.fail == i ? "Couldn't connect" : "";
        const uint32_t c = busy ? UI_WHITE : cur ? UI_GOOD : UI_WARN;
        lv_label_set_text(W.row_note[i], note);
        lv_obj_set_style_text_color(W.row_note[i], lv_color_hex(c), 0);
        lv_obj_set_style_text_opa(W.row_note[i], busy ? UI_OPA_T2 : LV_OPA_COVER, 0);
        lv_obj_set_hidden(W.row_spin[i], !busy);
        lv_obj_set_hidden(W.row_rssi[i], busy);
        ui_dim(W.row[i], W.connecting && !busy);
    }
}

static void connect_start(int i, const char *pass);
static void sheet_open(int i);

static void on_row(lv_event_t *e)
{
    const int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (W.connecting || i >= W.n) return;
    wifi_status_t s;
    wifi_get_status(&s);
    if (s.connected && !strcmp(s.ssid, W.ap[i].ssid)) return;      /* already on it */
    if (W.ap[i].secure) sheet_open(i);
    else connect_start(i, NULL);
}

static void rows_build(void)
{
    lv_obj_clean(W.list);
    for (int i = 0; i < W.n; i++) {
        const wifi_ap_t *a = &W.ap[i];
        lv_obj_t *r = ui_row(W.list, 16, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(r, lv_pct(100), LIST_ROW_H);
        lv_obj_set_style_pad_hor(r, 16, 0);
        lv_obj_set_style_bg_color(r, lv_color_white(), 0);
        lv_obj_set_style_border_color(r, lv_color_white(), 0);
        lv_obj_set_style_border_opa(r, 30, 0);
        lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_width(r, i < W.n - 1 ? 1 : 0, 0);
        ui_icon(r, ui_wifi_glyph(true, a->rssi, true), UI_WHITE, 0);
        lv_obj_t *n = ui_label(r, a->ssid, UI_W600, 21, UI_WHITE, LV_OPA_COVER);
        lv_label_set_long_mode(n, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_flex_grow(n, 1);
        W.row_note[i] = ui_label(r, "", UI_W600, 17, UI_GOOD, LV_OPA_COVER);
        lv_obj_t *lk = ui_icon(r, &img_li_lock_18, UI_WHITE, 0);
        lv_obj_set_style_image_opa(lk, a->secure ? UI_OPA_T2 : LV_OPA_TRANSP, 0);   /* keeps the column */
        char b[16];
        rssi_text(b, sizeof(b), a->rssi);
        W.row_rssi[i] = ui_label(r, b, UI_W500, 17, UI_WHITE, UI_OPA_T2);
        lv_obj_set_width(W.row_rssi[i], 84);
        lv_obj_set_style_text_align(W.row_rssi[i], LV_TEXT_ALIGN_RIGHT, 0);
        W.row_spin[i] = spinner(r, 24, UI_WHITE);
        ui_tap(r, on_row, (void *)(intptr_t)i);
        W.row[i] = r;
    }
    lv_obj_scroll_to_y(W.list, 0, LV_ANIM_OFF);
    rows_mark();
    empty_show();
}

/* scan: no hidden networks, one row per SSID (strongest AP), strongest first, current on top */
static void scan_take(const wifi_ap_t *raw, int n)
{
    wifi_status_t s;
    wifi_get_status(&s);
    W.n = 0;
    for (int i = 0; i < n; i++) {
        if (!raw[i].ssid[0]) continue;
        int k = 0;
        while (k < W.n && strcmp(W.ap[k].ssid, raw[i].ssid)) k++;
        if (k < W.n) {
            if (raw[i].rssi > W.ap[k].rssi) W.ap[k].rssi = raw[i].rssi;
            W.ap[k].secure |= raw[i].secure;
        } else if (W.n < MAX_AP) W.ap[W.n++] = raw[i];
    }
    for (int i = 1; i < W.n; i++)                                       /* insertion sort */
        for (int j = i; j > 0; j--) {
            const bool cj = s.connected && !strcmp(W.ap[j].ssid, s.ssid);
            const bool cp = s.connected && !strcmp(W.ap[j - 1].ssid, s.ssid);
            if (cp || (!cj && W.ap[j].rssi <= W.ap[j - 1].rssi)) break;
            wifi_ap_t t = W.ap[j]; W.ap[j] = W.ap[j - 1]; W.ap[j - 1] = t;
        }
}

static void scan_cb(const wifi_ap_t *list, int n, void *user)             /* Wi-Fi task */
{
    const int k = n < 0 ? -1 : n > MAX_RAW ? MAX_RAW : n;
    if (k > 0) memcpy(H.raw, list, (size_t)k * sizeof(wifi_ap_t));
    H.raw_n = k;
    H.scan_gen = (int)(intptr_t)user;
    __atomic_store_n(&H.scan_flag, 1, __ATOMIC_RELEASE);
}

static void scan_end(int n)
{
    W.scan = n < 0 ? SC_FAIL : SC_DONE;
    if (n >= 0) {
        W.fail = -1;
        scan_take(H.raw, n);
        rows_build();
    } else empty_show();
    scan_btn_show();
    status_show();                      /* the scan refreshed the signal of the one in use */
    ui_wifi_status_update();
    poll_update();
}

static void scan_start(void)
{
    if (W.scan == SC_BUSY || W.connecting) return;
    W.scan = SC_BUSY;
    W.scan_t0 = lv_tick_get();
    W.gen++;
    scan_btn_show();
    empty_show();
    poll_update();
    if (wifi_scan_async(scan_cb, (void *)(intptr_t)W.gen) != ESP_OK) scan_end(-1);
}
static void on_scan(lv_event_t *e) { (void)e; scan_start(); }

/* ---------------------------------------------------------------- connect */
static void conn_cb(wifi_result_t res, void *user)                       /* Wi-Fi task */
{
    H.res = res;
    H.conn_gen = (int)(intptr_t)user;
    __atomic_store_n(&H.conn_flag, 1, __ATOMIC_RELEASE);
}

static void sheet_busy(bool busy);
static void sheet_error(wifi_result_t res);

static void connect_end(wifi_result_t res)
{
    const int i = W.busy;
    W.connecting = false;
    W.busy = -1;
    if (res == WIFI_CONNECTED) {
        W.fail = -1;
        if (W.sheet_ap >= 0) sheet_close();
        /* the one in use goes on top */
        if (i > 0) { wifi_ap_t t = W.ap[i]; memmove(&W.ap[1], &W.ap[0], (size_t)i * sizeof(wifi_ap_t)); W.ap[0] = t; rows_build(); }
    } else if (W.sheet_ap >= 0) sheet_error(res);
    else W.fail = i;
    status_show();
    ui_wifi_status_update();
    rows_mark();
    scan_btn_show();
    poll_update();
}

static void connect_start(int i, const char *pass)
{
    if (W.connecting) return;
    if (W.forget_armed) forget_arm(false);
    W.connecting = true;
    W.busy = i;
    W.fail = -1;
    W.conn_t0 = lv_tick_get();
    W.gen++;
    rows_mark();
    scan_btn_show();
    poll_update();
    if (wifi_connect_async(W.ap[i].ssid, pass, conn_cb, (void *)(intptr_t)W.gen) != ESP_OK) connect_end(WIFI_ERR_FAILED);
}

static void poll_cb(lv_timer_t *t)
{
    (void)t;
    if (__atomic_load_n(&H.scan_flag, __ATOMIC_ACQUIRE)) {
        H.scan_flag = 0;
        if (W.scan == SC_BUSY && H.scan_gen == W.gen) scan_end(H.raw_n);
    }
    if (__atomic_load_n(&H.conn_flag, __ATOMIC_ACQUIRE)) {
        H.conn_flag = 0;
        if (W.connecting && H.conn_gen == W.gen) connect_end(H.res);
    }
    if (W.scan == SC_BUSY && lv_tick_elaps(W.scan_t0) > SCAN_TIMEOUT_MS) { W.gen++; scan_end(-1); }
    if (W.connecting && lv_tick_elaps(W.conn_t0) > CONNECT_TIMEOUT_MS) { W.gen++; connect_end(WIFI_ERR_FAILED); }
    if (W.forget_armed && lv_tick_elaps(W.forget_t) > FORGET_ARM_MS) forget_arm(false);
}

/* ---------------------------------------------------------------- password sheet */
static bool pass_ok(void) { return strlen(lv_textarea_get_text(W.ta)) >= PASS_MIN; }

static void join_show(void)
{
    const bool ok = pass_ok() || W.connecting;
    lv_obj_set_style_bg_opa(W.join, ok ? UI_OPA_PILL : 90, 0);
    lv_obj_set_style_text_opa(W.join_txt, ok ? LV_OPA_COVER : 150, 0);
}

static void msg_set(const char *t, bool err)
{
    lv_label_set_text(W.msg, t);
    lv_obj_set_style_text_color(W.msg, lv_color_hex(err ? UI_WARN : UI_WHITE), 0);
    lv_obj_set_style_text_opa(W.msg, err ? LV_OPA_COVER : UI_OPA_T2, 0);
}

static void sheet_busy(bool busy)
{
    lv_obj_set_hidden(W.join_spin, !busy);
    lv_label_set_text(W.join_txt, busy ? "Connecting\xE2\x80\xA6" : "Join");
    lv_obj_set_hidden(W.cancel, busy);
    lv_obj_set_state(W.ta, LV_STATE_DISABLED, busy);
    lv_obj_set_clickable(W.ta, !busy);
    lv_obj_set_clickable(W.kb, !busy);
    lv_obj_set_clickable(W.eye, !busy);
    if (busy) lv_buttonmatrix_set_button_ctrl_all(W.kb, LV_BUTTONMATRIX_CTRL_DISABLED);   /* the keys' disabled colours */
    else lv_buttonmatrix_clear_button_ctrl_all(W.kb, LV_BUTTONMATRIX_CTRL_DISABLED);
    join_show();
}

static void sheet_error(wifi_result_t res)
{
    sheet_busy(false);
    msg_set(res == WIFI_ERR_AUTH ? "Wrong password. Check it and try again."
            : res == WIFI_ERR_NO_AP ? "The network isn't answering. It may be out of range."
            : "Couldn't connect. Try again.", true);
}

static void join(void)
{
    if (W.connecting || !pass_ok()) return;
    sheet_busy(true);
    msg_set("", false);
    connect_start(W.sheet_ap, lv_textarea_get_text(W.ta));
}
static void on_join(lv_event_t *e) { (void)e; join(); }
static void on_cancel(lv_event_t *e) { (void)e; if (!W.connecting) sheet_close(); }

static void on_kb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_READY) join();
    else if (!W.connecting) sheet_close();                              /* LV_EVENT_CANCEL */
}

static void on_ta(lv_event_t *e)
{
    (void)e;
    if (!W.connecting) msg_set("At least 8 characters. Saved on this display only.", false);
    join_show();
}

static void on_eye(lv_event_t *e)
{
    (void)e;
    const bool hidden = !lv_textarea_get_password_mode(W.ta);
    lv_textarea_set_password_mode(W.ta, hidden);
    lv_label_set_text(lv_obj_get_child(W.eye, 0), hidden ? LV_SYMBOL_EYE_OPEN : LV_SYMBOL_EYE_CLOSE);
}

void ui_kb_style(lv_obj_t *kb)
{
    static const lv_font_t *f;
    if (!f) f = ui_font_fallback(UI_W500, 26, &lv_font_montserrat_24);  /* the key symbols */
    lv_obj_set_style_bg_color(kb, lv_color_hex(0x0F1A3C), 0);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(kb, 0, 0);
    lv_obj_set_style_radius(kb, 0, 0);
    lv_obj_set_style_pad_all(kb, 14, 0);
    lv_obj_set_style_pad_gap(kb, 10, 0);
    lv_obj_set_style_bg_color(kb, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, 38, LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 12, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_text_font(kb, f, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, 20, LV_PART_ITEMS | LV_STATE_CHECKED);      /* mode keys: quieter */
    lv_obj_set_style_bg_color(kb, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(kb, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(kb, 120, LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(kb, lv_color_white(), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(kb, 14, LV_PART_ITEMS | LV_STATE_DISABLED);    /* busy (Wi-Fi connecting) */
    lv_obj_set_style_bg_color(kb, lv_color_white(), LV_PART_ITEMS | LV_STATE_DISABLED);
    lv_obj_set_style_text_color(kb, lv_color_white(), LV_PART_ITEMS | LV_STATE_DISABLED);
    lv_obj_set_style_text_opa(kb, 110, LV_PART_ITEMS | LV_STATE_DISABLED);
}

static void sheet_build(void)
{
    lv_obj_t *scr = lv_obj_get_screen(W.list);
    W.sheet = ui_box(scr, 0, 0, UI_W, UI_H);
    lv_obj_set_style_bg_color(W.sheet, lv_color_hex(0x0B1430), 0);
    lv_obj_set_style_bg_opa(W.sheet, LV_OPA_COVER, 0);      /* opaque: the page under it is not drawn */
    lv_obj_set_clickable(W.sheet, true);                                /* nothing underneath */

    const int32_t card_h = UI_H - KB_H - 2 * 40;
    lv_obj_t *c = ui_card(W.sheet, (UI_W - SHEET_W) / 2, 40, SHEET_W, card_h, LV_OPA_COVER, UI_RADIUS);
    lv_obj_set_style_bg_color(c, lv_color_hex(0x202A46), 0);           /* solid: nothing shows through */
    lv_obj_t *t = ui_row(c, 12, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(t, 36, 30);
    ui_icon(t, &img_li_lock_18, UI_WHITE, 0);
    W.sh_title = ui_label(t, "", UI_W600, 28, UI_WHITE, LV_OPA_COVER);
    lv_label_set_long_mode(W.sh_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(W.sh_title, SHEET_W - 2 * 36 - 30);

    W.ta = lv_textarea_create(c);
    lv_obj_set_pos(W.ta, 36, 92);
    lv_obj_set_size(W.ta, SHEET_W - 72, 64);
    lv_textarea_set_one_line(W.ta, true);
    lv_textarea_set_password_mode(W.ta, true);
    lv_textarea_set_password_show_time(W.ta, 800);
    lv_textarea_set_max_length(W.ta, PASS_MAX);
    lv_textarea_set_placeholder_text(W.ta, "Password");
    lv_obj_set_style_bg_color(W.ta, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(W.ta, 30, 0);
    lv_obj_set_style_radius(W.ta, 16, 0);
    lv_obj_set_style_border_color(W.ta, lv_color_white(), 0);
    lv_obj_set_style_border_width(W.ta, 2, 0);
    lv_obj_set_style_border_opa(W.ta, 150, 0);
    lv_obj_set_style_shadow_width(W.ta, 0, 0);
    lv_obj_set_style_outline_width(W.ta, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(W.ta, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_pad_left(W.ta, 20, 0);
    lv_obj_set_style_pad_right(W.ta, 72, 0);
    lv_obj_set_style_pad_ver(W.ta, 16, 0);
    lv_obj_set_style_text_font(W.ta, ui_font(UI_W500, 26), 0);
    lv_obj_set_style_text_color(W.ta, lv_color_white(), 0);
    lv_obj_set_style_text_color(W.ta, lv_color_white(), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_text_opa(W.ta, 120, LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(W.ta, lv_color_white(), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(W.ta, 2, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_side(W.ta, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(W.ta, LV_OPA_TRANSP, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_add_event_cb(W.ta, on_ta, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(W.ta, on_join, LV_EVENT_READY, NULL);           /* the keyboard's Enter */

    W.eye = ui_box(c, 36 + SHEET_W - 72 - 64, 92, 64, 64);              /* show / hide the password */
    lv_obj_t *el = lv_label_create(W.eye);
    lv_label_set_text(el, LV_SYMBOL_EYE_OPEN);
    lv_obj_set_style_text_font(el, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(el, lv_color_white(), 0);
    lv_obj_set_style_text_opa(el, UI_OPA_T2, 0);
    lv_obj_center(el);
    ui_tap(W.eye, on_eye, NULL);

    W.msg = ui_label(c, "", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(W.msg, 38, 172);

    lv_obj_t *br = ui_row(c, 14, LV_FLEX_ALIGN_CENTER);
    W.cancel = pill(br, false, &t, "Cancel");
    ui_tap(W.cancel, on_cancel, NULL);
    W.join = pill(br, true, &W.join_txt, "Join");
    W.join_spin = spinner(W.join, 22, NAVY_TXT);
    lv_obj_move_to_index(W.join_spin, 0);
    ui_tap(W.join, on_join, NULL);
    lv_obj_align(br, LV_ALIGN_BOTTOM_RIGHT, -36, -28);

    W.kb = lv_keyboard_create(W.sheet);
    lv_obj_set_size(W.kb, UI_W, KB_H);
    lv_obj_align(W.kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_popovers(W.kb, false);
    ui_kb_style(W.kb);
    lv_keyboard_set_textarea(W.kb, W.ta);
    lv_obj_add_event_cb(W.kb, on_kb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(W.kb, on_kb, LV_EVENT_CANCEL, NULL);
}

static void sheet_open(int i)
{
    if (!W.sheet) sheet_build();
    W.sheet_ap = i;
    char b[64];
    snprintf(b, sizeof(b), "Join \xE2\x80\x9C%s\xE2\x80\x9D", W.ap[i].ssid);
    lv_label_set_text(W.sh_title, b);
    lv_textarea_set_text(W.ta, "");
    lv_textarea_set_password_mode(W.ta, true);
    lv_label_set_text(lv_obj_get_child(W.eye, 0), LV_SYMBOL_EYE_OPEN);
    lv_keyboard_set_mode(W.kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_add_state(W.ta, LV_STATE_FOCUSED);
    if (lv_obj_get_group(W.ta)) lv_group_focus_obj(W.ta);               /* sim: the PC keyboard types too */
    sheet_busy(false);
    msg_set("At least 8 characters. Saved on this display only.", false);
    lv_obj_set_hidden(W.sheet, false);
    lv_obj_move_foreground(W.sheet);
}

static void sheet_close(void)
{
    W.sheet_ap = -1;
    if (!W.sheet) return;
    lv_textarea_set_text(W.ta, "");                                     /* no password left on screen */
    lv_obj_remove_state(W.ta, LV_STATE_FOCUSED);
    lv_obj_set_hidden(W.sheet, true);
}

/* ---------------------------------------------------------------- build */
void ui_wifi_build(lv_obj_t *p, int32_t pad, int32_t w, int32_t h)
{
    W.pad = pad;
    W.w = w;

    /* status: the network in use */
    lv_obj_t *chip = ui_card(p, pad, 120, 64, 64, 30, 32);
    W.st_icon = ui_icon(chip, &img_li_wifi_24, UI_WHITE, 0);
    lv_obj_center(W.st_icon);
    lv_obj_t *col = ui_col(p, 6, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, pad + 84, 120);
    W.st_title = ui_label(col, "", UI_W600, 24, UI_WHITE, LV_OPA_COVER);
    lv_obj_t *kv = ui_row(col, 10, LV_FLEX_ALIGN_END);
    W.st_k1 = ui_label(kv, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
    W.st_v1 = ui_label(kv, "", UI_W600, 18, UI_WHITE, LV_OPA_COVER);
    W.st_k2 = ui_label(kv, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_margin_left(W.st_k2, 22, 0);
    W.st_v2 = ui_label(kv, "", UI_W600, 18, UI_WHITE, LV_OPA_COVER);
    W.forget = pill(p, false, &W.forget_txt, "Forget");
    lv_obj_align(W.forget, LV_ALIGN_TOP_RIGHT, -pad, 126);
    ui_tap(W.forget, on_forget, NULL);

    lv_obj_t *hr = ui_card(p, pad, 212, w - 2 * pad, 1, 38, 0);
    lv_obj_set_style_bg_color(hr, lv_color_white(), 0);

    /* networks */
    lv_obj_t *nt = ui_label(p, "Networks", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(nt, pad, 244);
    W.scan_btn = pill(p, false, &W.scan_txt, "Scan");
    W.scan_icon = ui_icon(W.scan_btn, &img_li_refresh_22, UI_WHITE, 0);
    W.scan_spin = spinner(W.scan_btn, 22, UI_WHITE);
    lv_obj_move_to_index(W.scan_icon, 0);
    lv_obj_move_to_index(W.scan_spin, 1);
    lv_obj_align(W.scan_btn, LV_ALIGN_TOP_RIGHT, -pad, 232);
    ui_tap(W.scan_btn, on_scan, NULL);

    W.list = ui_col(p, 0, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(W.list, pad - 16, 300);
    lv_obj_set_size(W.list, w - 2 * pad + 32, h - 300 - 20);
    lv_obj_set_scrollable(W.list, true);
    lv_obj_set_scroll_dir(W.list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(W.list, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_width(W.list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(W.list, lv_color_white(), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(W.list, 90, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(W.list, 2, LV_PART_SCROLLBAR);
    W.empty = ui_label(p, "", UI_W500, 19, UI_WHITE, UI_OPA_T2);
    lv_obj_set_pos(W.empty, pad, 324);

    W.poll = lv_timer_create(poll_cb, POLL_MS, NULL);
    lv_timer_pause(W.poll);
    status_show();
    scan_btn_show();
    empty_show();
}

/* every second (ui.c): the link changed under the page (dropped, forgotten, back): its status and
 * the list's "Connected" mark again */
void ui_wifi_page_tick(void)
{
    if (!W.list) return;
    static bool was;
    static char was_ssid[33];
    wifi_status_t s;
    wifi_get_status(&s);
    if (s.connected == was && !strcmp(s.ssid, was_ssid)) return;
    was = s.connected;
    snprintf(was_ssid, sizeof(was_ssid), "%s", s.ssid);
    status_show();
    rows_mark();
}

/* selected in the list: fresh status; the first time, a scan */
void ui_wifi_shown(void)
{
    if (!W.list) return;
    status_show();
    if (W.scan == SC_IDLE) scan_start();
}
