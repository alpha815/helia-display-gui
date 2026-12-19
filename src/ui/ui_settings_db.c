/*
 * ui_settings_db.c  -  Settings > Database
 */
#include "ui_priv.h"
#include "ui_theme.h"
#include "weather_model.h"
#include <stdio.h>
#include <string.h>

#define SRC_ROW_H 80
#define LEFT_W 452
#define COL_GAP 48
#define TOP_Y 108
#define COLS_Y 236
#define CHECK_POLL_MS 150

typedef enum { R_BEDROOM, R_STATION, R_OUTAIR, R_OWM, R_COUNT } row_t;
static const struct { const char *name, *sub; const lv_image_dsc_t *icon; metric_src_t src; } ROW[R_COUNT] = {
    [R_BEDROOM] = {"Bedroom sensor", "Every 30 s", &img_li_bed_20, SRC_BEDROOM},
    [R_STATION] = {"Weather station", "Every 60 s", &img_li_station_20, SRC_STATION},
    [R_OUTAIR]  = {"Outdoor air sensor", "Every 60 s", &img_li_mask_20, SRC_OUT_AIR},
    [R_OWM]     = {"Forecast", "", &img_li_globe_20, SRC_COUNT},      /* sub: the provider */
};

typedef enum { KV_URL, KV_ORG, KV_BUCKET, KV_POLL, KV_QUERIES, KV_COUNT } kv_t;
static const char *const KV_KEY[KV_COUNT] = {"Server", "Organisation", "Bucket", "Asks every", "Queries"};

static struct {
    lv_obj_t *st_icon, *st_word, *st_line, *st_err;
    lv_obj_t *chk, *chk_icon, *chk_spin, *chk_txt;
    lv_timer_t *chk_tm;
    ui_refresh_t chk_last;
    lv_obj_t *dot[R_COUNT], *word[R_COUNT], *when[R_COUNT], *owm_sub;
    lv_obj_t *kv[KV_COUNT];
    const ui_state_t *s;
} B;

/* ---------------------------------------------------------------- text */
/* "14:29", or with `ago` "14:29 (17 min ago)" / "(2 h ago)"; "never" */
static void fmt_at(time_t now, time_t t, bool ago, char *b, size_t n)
{
    char hm[16];
    if (!t) { snprintf(b, n, "never"); return; }
    ui_fmt_hm(t, hm, sizeof(hm));
    const long min = (long)(now - t) / 60;
    if (t < ui_day_start(now, 0)) snprintf(b, n, "%s, yesterday or earlier", hm);
    else if (!ago) snprintf(b, n, "%s", hm);
    else if (min < 120) snprintf(b, n, "%s (%ld min ago)", hm, min);
    else snprintf(b, n, "%s (%ld h ago)", hm, min / 60);
}

static void thousands(uint32_t v, char *b, size_t n)
{
    if (v >= 1000000) snprintf(b, n, "%u,%03u,%03u", v / 1000000, v / 1000 % 1000, v % 1000);
    else if (v >= 1000) snprintf(b, n, "%u,%03u", v / 1000, v % 1000);
    else snprintf(b, n, "%u", v);
}

/* the newest sample of any metric of a source, 0 = never */
static time_t src_last(const ui_state_t *s, metric_src_t src)
{
    time_t t = 0;
    for (int m = 0; m < M_COUNT; m++)
        if (metric_def((metric_id_t)m)->src == src && s->live.t[m] > t) t = s->live.t[m];
    return t;
}

/* ---------------------------------------------------------------- check now */
static void check_show(ui_refresh_t st)
{
    static const char *const T[] = {"Check now", "Checking\xE2\x80\xA6", "Checked", "No answer"};
    lv_label_set_text(B.chk_txt, T[st]);
    lv_obj_set_hidden(B.chk_spin, st != UI_REFRESH_BUSY);
    lv_obj_set_hidden(B.chk_icon, st == UI_REFRESH_BUSY);
    lv_image_set_src(B.chk_icon, st == UI_REFRESH_OK ? &img_li_check_24 : st == UI_REFRESH_FAIL ? &img_li_alert_24
                                                                                                : &img_li_refresh_22);
    const uint32_t c = st == UI_REFRESH_OK ? UI_GOOD : st == UI_REFRESH_FAIL ? UI_WARN : UI_WHITE;
    lv_obj_set_style_image_recolor(B.chk_icon, lv_color_hex(c), 0);
    lv_obj_set_style_image_recolor_opa(B.chk_icon, LV_OPA_COVER, 0);
}

static void check_tick(lv_timer_t *t)
{
    (void)t;
    const ui_refresh_t st = ui_refresh_state();
    if (st != B.chk_last) { B.chk_last = st; check_show(st); }
    if (st == UI_REFRESH_IDLE) lv_timer_pause(B.chk_tm);
}

static void on_keys(lv_event_t *e) { ui_keys_open(lv_event_get_target_obj(e)); }

static void on_check(lv_event_t *e)
{
    (void)e;
    ui_refresh_now();                   /* no-op while one is running */
    B.chk_last = ui_refresh_state();
    check_show(B.chk_last);
    lv_timer_resume(B.chk_tm);
}

/* ---------------------------------------------------------------- update */
static void row_set(row_t r, uint32_t rgb, const char *word, const char *when)
{
    lv_obj_set_style_bg_color(B.dot[r], lv_color_hex(rgb), 0);
    lv_obj_set_style_bg_opa(B.dot[r], rgb == UI_WHITE ? 90 : LV_OPA_COVER, 0);
    lv_label_set_text(B.word[r], word);
    lv_obj_set_style_text_color(B.word[r], lv_color_hex(rgb), 0);
    lv_obj_set_style_text_opa(B.word[r], rgb == UI_WHITE ? UI_OPA_T2 : LV_OPA_COVER, 0);
    lv_label_set_text(B.when[r], when);
}

/* a sensor source: nothing ever reported = not installed; any metric stale = offline */
static void sensor_row(const ui_state_t *s, row_t r)
{
    const metric_src_t src = ROW[r].src;
    int n_all = 0, n_off = 0;
    for (int m = 0; m < M_COUNT; m++) {
        if (metric_def((metric_id_t)m)->src != src || s->q[m] == Q_NONE) continue;
        if (m == M_OUT_HEAT || m == M_OUT_DEW || m == M_OUT_GUST || m == M_OUT_WDIR) continue;   /* derived / paired */
        n_all++;
        if (s->q[m] == Q_STALE) n_off++;
    }
    char at[48], b[64];
    const time_t last = src_last(s, src);
    if (!n_all) { row_set(r, UI_WHITE, "Not installed", "Never reported"); return; }
    if (s->db_down) {
        fmt_at(s->now, last, false, at, sizeof(at));
        snprintf(b, sizeof(b), "Last seen %s", at);
        row_set(r, UI_WHITE, "Unknown", b);                         /* the database is the one cause */
        return;
    }
    if (!n_off) {
        fmt_at(s->now, last, false, at, sizeof(at));
        snprintf(b, sizeof(b), "Last sample %s", at);
        row_set(r, UI_GOOD, "Live", b);
    } else if (n_off < n_all) {
        snprintf(b, sizeof(b), "%d of %d sensors offline", n_off, n_all);
        row_set(r, UI_WARN, "Partly offline", b);
    } else {
        fmt_at(s->now, last, true, at, sizeof(at));
        snprintf(b, sizeof(b), "Since %s", at);
        row_set(r, UI_WARN, "Offline", b);
    }
}

static void owm_row(const ui_state_t *s)
{
    wx_status_t w;
    weather_get_status(&w);
    char at[48], b[64];
    snprintf(b, sizeof(b), "%s, every %u min", w.provider, (unsigned)(w.poll_s / 60));
    lv_label_set_text(B.owm_sub, b);
    if (!w.place_set) row_set(R_OWM, UI_WARN, "No place set", "Choose it under Location");
    else if (!s->wx_live) {
        fmt_at(s->now, s->wx.updated, true, at, sizeof(at));
        snprintf(b, sizeof(b), "Since %s", at);
        row_set(R_OWM, UI_WARN, "Offline", b);
    } else {
        fmt_at(s->now, s->wx.updated, false, at, sizeof(at));
        snprintf(b, sizeof(b), "Updated %s", at);
        row_set(R_OWM, UI_GOOD, "Live", b);
    }
}

void ui_db_update(const ui_state_t *s)
{
    if (!B.st_word || !s) return;
    B.s = s;
    db_status_t d;
    climate_get_db_status(&d);
    char at[48], b[128];

    /* server */
    lv_label_set_text(B.st_word, d.connected ? "Connected" : "Not reachable");
    lv_obj_set_style_text_color(B.st_word, lv_color_hex(d.connected ? UI_GOOD : UI_WARN), 0);
    fmt_at(s->now, d.last_ok, !d.connected, at, sizeof(at));
    if (d.connected) snprintf(b, sizeof(b), "Last answer %s, in %u ms", at, (unsigned)d.latency_ms);
    else snprintf(b, sizeof(b), "Last answer %s", at);
    lv_label_set_text(B.st_line, b);
    lv_obj_set_hidden(B.st_err, d.connected || !d.last_error[0]);
    lv_label_set_text(B.st_err, d.last_error);
    lv_obj_set_style_image_recolor(B.st_icon, lv_color_hex(d.connected ? UI_WHITE : UI_WARN), 0);

    /* sources */
    for (int r = R_BEDROOM; r <= R_OUTAIR; r++) sensor_row(s, (row_t)r);
    owm_row(s);

    /* connection */
    lv_label_set_text(B.kv[KV_URL], d.url[0] ? d.url : "Not set");
    lv_label_set_text(B.kv[KV_ORG], d.org[0] ? d.org : "Not set");
    lv_label_set_text(B.kv[KV_BUCKET], d.bucket[0] ? d.bucket : "Not set");
    snprintf(b, sizeof(b), "%u s", (unsigned)d.poll_s);
    lv_label_set_text(B.kv[KV_POLL], b);
    char ok[16], fail[16];
    thousands(d.q_ok, ok, sizeof(ok));
    thousands(d.q_fail, fail, sizeof(fail));
    snprintf(b, sizeof(b), "%s answered, %s failed", ok, fail);
    lv_label_set_text(B.kv[KV_QUERIES], b);
}

/* ---------------------------------------------------------------- build */
static lv_obj_t *hairline(lv_obj_t *p, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_t *l = ui_card(p, x, y, w, h, 38, 0);
    lv_obj_set_style_bg_color(l, lv_color_white(), 0);
    return l;
}

void ui_db_build(lv_obj_t *p, int32_t pad, int32_t w, int32_t h)
{
    (void)h;
    /* server status */
    lv_obj_t *chip = ui_card(p, pad, TOP_Y + 12, 64, 64, 30, 32);
    B.st_icon = ui_icon(chip, &img_li_db_22, UI_WHITE, LV_OPA_COVER);
    lv_obj_center(B.st_icon);
    lv_obj_t *col = ui_col(p, 6, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(col, pad + 84, TOP_Y + 4);
    lv_obj_t *t = ui_row(col, 14, LV_FLEX_ALIGN_END);
    ui_label(t, "InfluxDB", UI_W600, 24, UI_WHITE, LV_OPA_COVER);
    B.st_word = ui_label(t, "", UI_W600, 18, UI_GOOD, LV_OPA_COVER);
    B.st_line = ui_label(col, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
    B.st_err = ui_label(col, "", UI_W500, 17, UI_WARN, LV_OPA_COVER);

    lv_obj_t *act = ui_row(p, 12, LV_FLEX_ALIGN_CENTER);                /* Keys, Check now */
    lv_obj_t *kb = ui_row(act, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(kb, 52);
    lv_obj_set_style_pad_hor(kb, 24, 0);
    lv_obj_set_style_radius(kb, 26, 0);
    lv_obj_set_style_bg_color(kb, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(kb, 34, 0);
    lv_obj_set_ext_click_area(kb, 8);
    ui_icon(kb, &img_li_lock_18, UI_WHITE, 0);
    ui_label(kb, "Keys", UI_W600, 20, UI_WHITE, LV_OPA_COVER);
    ui_tap(kb, on_keys, NULL);
    B.chk = ui_row(act, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(B.chk, 52);
    lv_obj_set_style_pad_hor(B.chk, 24, 0);
    lv_obj_set_style_radius(B.chk, 26, 0);
    lv_obj_set_style_bg_color(B.chk, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(B.chk, 34, 0);
    lv_obj_set_ext_click_area(B.chk, 8);
    B.chk_icon = ui_icon(B.chk, &img_li_refresh_22, UI_WHITE, LV_OPA_COVER);
    B.chk_spin = lv_spinner_create(B.chk);
    lv_obj_set_size(B.chk_spin, 22, 22);
    lv_obj_set_clickable(B.chk_spin, false);
    lv_spinner_set_anim_params(B.chk_spin, 900, 240);
    lv_obj_set_style_arc_width(B.chk_spin, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(B.chk_spin, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(B.chk_spin, 56, LV_PART_MAIN);
    lv_obj_set_style_arc_width(B.chk_spin, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(B.chk_spin, lv_color_white(), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(B.chk_spin, true, LV_PART_INDICATOR);
    B.chk_txt = ui_label(B.chk, "", UI_W600, 20, UI_WHITE, LV_OPA_COVER);
    lv_obj_align(act, LV_ALIGN_TOP_RIGHT, -pad, TOP_Y + 18);
    ui_tap(B.chk, on_check, NULL);
    B.chk_tm = lv_timer_create(check_tick, CHECK_POLL_MS, NULL);
    lv_timer_pause(B.chk_tm);
    check_show(UI_REFRESH_IDLE);

    hairline(p, pad, 212, w - 2 * pad, 1);

    /* left: sources */
    lv_obj_t *hd = ui_label(p, "Sources", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(hd, pad, COLS_Y);
    lv_obj_t *hh = ui_label(p, "Sensors via the database, forecast direct", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_align_to(hh, hd, LV_ALIGN_OUT_RIGHT_BOTTOM, 14, -2);
    for (int r = 0; r < R_COUNT; r++) {
        const int32_t y = COLS_Y + 44 + r * SRC_ROW_H;
        if (r) hairline(p, pad, y, LEFT_W, 1);
        lv_obj_t *ic = ui_card(p, pad, y + 18, 44, 44, 26, 22);
        lv_obj_t *im = ui_icon(ic, ROW[r].icon, UI_WHITE, 0);
        lv_obj_center(im);
        lv_obj_t *c = ui_col(p, 4, LV_FLEX_ALIGN_START);
        lv_obj_set_pos(c, pad + 60, y + 16);
        ui_label(c, ROW[r].name, UI_W600, 20, UI_WHITE, LV_OPA_COVER);
        lv_obj_t *sl = ui_label(c, ROW[r].sub, UI_W500, 16, UI_WHITE, UI_OPA_T2);
        if (r == R_OWM) B.owm_sub = sl;
        /* right: state word with a dot, its time under it */
        lv_obj_t *rc = ui_col(p, 4, LV_FLEX_ALIGN_END);
        lv_obj_set_width(rc, 230);
        lv_obj_set_pos(rc, pad + LEFT_W - 230, y + 16);
        lv_obj_t *wr = ui_row(rc, 8, LV_FLEX_ALIGN_CENTER);
        B.dot[r] = ui_card(wr, 0, 0, 10, 10, LV_OPA_COVER, 5);
        B.word[r] = ui_label(wr, "", UI_W600, 18, UI_GOOD, LV_OPA_COVER);
        B.when[r] = ui_label(rc, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
        lv_obj_set_width(B.when[r], 230);
        lv_obj_set_style_text_align(B.when[r], LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(B.when[r], LV_LABEL_LONG_MODE_WRAP);
    }

    /* right: connection (read only) */
    const int32_t x2 = pad + LEFT_W + COL_GAP, w2 = w - pad - x2;
    hairline(p, pad + LEFT_W + COL_GAP / 2, COLS_Y + 6, 1, 44 + R_COUNT * SRC_ROW_H - 12);
    hd = ui_label(p, "Connection", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    lv_obj_set_pos(hd, x2, COLS_Y);
    lv_obj_t *kc = ui_col(p, 14, LV_FLEX_ALIGN_START);
    lv_obj_set_pos(kc, x2, COLS_Y + 52);
    for (int k = 0; k < KV_COUNT; k++) {
        lv_obj_t *g = ui_col(kc, 2, LV_FLEX_ALIGN_START);
        ui_label(g, KV_KEY[k], UI_W500, 16, UI_WHITE, UI_OPA_T2);
        B.kv[k] = ui_label(g, "", UI_W600, 19, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_width(B.kv[k], w2);
        lv_label_set_long_mode(B.kv[k], LV_LABEL_LONG_MODE_DOTS);
    }
}
