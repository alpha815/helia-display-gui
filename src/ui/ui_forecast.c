/*
 * ui_forecast.c  -  Forecast page
 */
#include "ui_env.h"
#include "ui_priv.h"
#include "ui_theme.h"
#include "ui_comp.h"
#include "ui_chart24.h"
#include "platform_hooks.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define NDAYS 5
#define NTABS 4

static const lv_image_dsc_t *const WX64[UI_WX_COUNT] = UI_WX_TABLE_64;

static struct {
    lv_obj_t *place;
    struct { lv_obj_t *card, *name, *date, *drop, *pop, *icon, *hi, *lo, *cond; } day[NDAYS];
    lv_obj_t *tab[NTABS], *tab_txt[NTABS], *chart;
    slots_kind_t kind;
    int sel;                       /* selected day: 0 = today (now + 24 h) */
    lv_obj_t *title, *sub, *head;
    lv_obj_t *rise, *set, *len, *arc, *sun_cap;
    lv_obj_t *moon, *moon_name, *moon_sub, *moon_cap;
    const ui_state_t *last;
} F;

/* ---------------------------------------------------------------- build */
static void on_day(lv_event_t *e);

static void build_days(lv_obj_t *t)
{
    const int32_t dw = (1216 - 4 * 16) / 5;
    for (int i = 0; i < NDAYS; i++) {
        lv_obj_t *c = ui_card(t, 32 + i * (dw + 16), 96, dw, 148, UI_OPA_GLASS, 24);
        F.day[i].card = c;
        ui_tap(c, on_day, (void *)(intptr_t)i);
        lv_obj_t *col = ui_col(c, 0, LV_FLEX_ALIGN_START);
        lv_obj_set_pos(col, 20, 16);
        lv_obj_t *hr = ui_row(col, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_width(hr, dw - 40);
        lv_obj_set_flex_align(hr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_t *nm = ui_row(hr, 6, LV_FLEX_ALIGN_END);
        F.day[i].name = ui_label(nm, "", UI_W700, 22, UI_WHITE, LV_OPA_COVER);
        F.day[i].date = ui_label(nm, "", UI_W500, 17, UI_WHITE, UI_OPA_T2);
        lv_obj_set_style_translate_y(F.day[i].date, -1, 0);
        lv_obj_t *pr = ui_row(hr, 2, LV_FLEX_ALIGN_CENTER);
        F.day[i].drop = ui_icon(pr, &img_li_drop_13, UI_WHITE, LV_OPA_COVER);
        F.day[i].pop = ui_label(pr, "", UI_W500, 16, UI_WHITE, UI_OPA_T3);
        lv_obj_t *br = ui_row(col, 10, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_margin_top(br, 6, 0);
        F.day[i].icon = ui_icon(br, WX64[UI_WX_SUN], 0, 0);
        lv_obj_t *tc = ui_col(br, 0, LV_FLEX_ALIGN_START);
        F.day[i].hi = ui_label(tc, "", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
        lv_obj_set_style_margin_bottom(F.day[i].hi, -3, 0);      /* line-height 1.1 */
        F.day[i].lo = ui_label(tc, "", UI_W500, 22, UI_WHITE, UI_OPA_T3);
        F.day[i].cond = ui_label(col, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
        lv_obj_set_style_margin_top(F.day[i].cond, 4, 0);
    }
}

static void set_tabs(void)
{
    for (int i = 0; i < NTABS; i++) {
        bool on = i == (int)F.kind;
        lv_obj_set_style_bg_opa(F.tab[i], on ? UI_OPA_PILL : UI_OPA_TILE, 0);
        lv_obj_set_style_text_color(F.tab_txt[i], lv_color_hex(on ? UI_PILL_TEXT : UI_WHITE), 0);
        lv_obj_set_style_text_opa(F.tab_txt[i], on ? LV_OPA_COVER : UI_OPA_T2, 0);
    }
}


static const char *const MO[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/* Daylight and Moon for the selected day */
static void sky_day_show(void)
{
    const ui_state_t *s = F.last;
    if (!s) return;
    const wx_snapshot_t *w = &s->wx;
    const int k = F.sel;
    char b[64], dn[24] = "";
    if (k > 0) {                                                /* "Daylight · Monday" */
        struct tm tm;
        const time_t d0 = ui_day_start(s->now, k);
        ui_local(d0, &tm);
        static const char *const WD[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        snprintf(dn, sizeof(dn), "%s", WD[tm.tm_wday]);
    }
    snprintf(b, sizeof(b), k ? "Daylight \xC2\xB7 %s" : "Daylight", dn);
    lv_label_set_text(F.sun_cap, b);
    snprintf(b, sizeof(b), k ? "Moon \xC2\xB7 %s night" : "Moon", dn);
    lv_label_set_text(F.moon_cap, b);

    time_t rise, set;
    const bool sun = w->ok && ui_sun_day(w, s->now, k, &rise, &set);
    ui_fmt_hm(sun ? rise : 0, b, sizeof(b));
    lv_label_set_text(F.rise, b);
    ui_fmt_hm(sun ? set : 0, b, sizeof(b));
    lv_label_set_text(F.set, b);
    const long len = sun ? (long)(set - rise) / 60 : 0;
    snprintf(b, sizeof(b), "%ld h %ld min", len / 60, len % 60);
    lv_label_set_text(F.len, sun ? b : "--");
    lv_obj_set_hidden(F.arc, !sun);                             /* no sun times yet */
    if (sun) ui_sunarc_set(F.arc, k ? -1.0f : (float)(s->now - rise) / (float)(set - rise));

    /* today: the moon now; another day: that evening's (21:00), the next phase by date */
    const bool clk = platform_time_synced();
    ui_moon_t m;
    ui_wx_moon(k ? ui_day_start(s->now, k) + 21 * 3600 : s->now, &m);
    ui_moon_set(F.moon, m.illum, m.waning);
    lv_label_set_text(F.moon_name, clk ? m.name : "--");
    if (k && m.next_days > 0) {
        struct tm tm;
        const time_t at = ui_day_start(s->now, k + m.next_days);
        ui_local(at, &tm);
        snprintf(b, sizeof(b), "%.0f%% lit \xC2\xB7 %s on %d %s", (double)m.illum, m.next, tm.tm_mday, MO[tm.tm_mon]);
    } else if (m.next_days <= 0) snprintf(b, sizeof(b), "%.0f%% lit \xC2\xB7 %s %s", (double)m.illum, m.next, k ? "that night" : "today");
    else snprintf(b, sizeof(b), "%.0f%% lit \xC2\xB7 %s in %d day%s", (double)m.illum, m.next, m.next_days, m.next_days == 1 ? "" : "s");
    lv_label_set_text(F.moon_sub, clk ? b : "");
}

static void update_chart(void)
{
    for (int i = 0; i < NDAYS; i++) {
        ui_glass_set_opa(F.day[i].card, i == F.sel ? UI_OPA_GLASS_HI : UI_OPA_GLASS);
        lv_obj_set_style_border_width(F.day[i].card, i == F.sel && F.sel ? 2 : 0, 0);
        lv_obj_set_style_border_color(F.day[i].card, lv_color_white(), 0);
        lv_obj_set_style_border_opa(F.day[i].card, 115, 0);
    }
    if (!F.last) return;
    if (F.kind == SLOTS_WIND) lv_label_set_text_fmt(F.sub, "\xC2\xB7 %s, hourly", u_wind_unit());
    else lv_label_set_text(F.sub, "\xC2\xB7 hourly");
    if (F.sel == 0) lv_label_set_text(F.title, "Today and tonight");
    else {
        char b[40];
        ui_fmt_date(ui_day_start(F.last->now, F.sel), b, sizeof(b));    /* "Monday, 7 December" */
        lv_label_set_text(F.title, b);
    }
    chart24_slot_t cs[CHART24_MAX];
    int n = ui_slots(F.last, F.kind, true, F.sel, cs, CHART24_MAX);
    ui_chart24_set(F.chart, cs, n);
    sky_day_show();
}

void ui_forecast_select_day(int day)
{
    if (day < 0 || day >= NDAYS || (F.last && day >= F.last->n_days)) day = 0;
    F.sel = day;
    update_chart();
}

static void on_day(lv_event_t *e)
{
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    ui_forecast_select_day(d == F.sel ? 0 : d);     /* tap the selected day again: back to the next 24 h */
}

static void on_tab(lv_event_t *e)
{
    F.kind = (slots_kind_t)(intptr_t)lv_event_get_user_data(e);
    set_tabs();
    update_chart();
}

static void build_chart(lv_obj_t *t)
{
    lv_obj_t *card = ui_card(t, 32, 260, 1216, 344, UI_OPA_GLASS, UI_RADIUS);
    lv_obj_t *hr = ui_row(card, 0, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(hr, 24, 18);
    lv_obj_set_width(hr, 1168);
    lv_obj_set_flex_align(hr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *tt = ui_row(hr, 6, LV_FLEX_ALIGN_END);
    F.title = ui_label(tt, "Today and tonight", UI_W600, 22, UI_WHITE, LV_OPA_COVER);
    F.sub = ui_label(tt, "\xC2\xB7 hourly", UI_W500, 18, UI_WHITE, UI_OPA_T2);
    lv_obj_set_style_translate_y(F.sub, -1, 0);

    static const char *const TABS[NTABS] = {"Temperature", "Rain", "Wind", "Humidity"};
    static const slots_kind_t KIND[NTABS] = {SLOTS_TEMP, SLOTS_RAIN, SLOTS_WIND, SLOTS_HUM};
    lv_obj_t *tr = ui_row(hr, 10, LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < NTABS; i++) {
        lv_obj_t *b = ui_row(tr, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_height(b, 40);
        lv_obj_set_style_pad_hor(b, 18, 0);
        lv_obj_set_style_radius(b, 20, 0);
        lv_obj_set_style_bg_color(b, lv_color_white(), 0);
        lv_obj_set_clickable(b, true);
        lv_obj_set_ext_click_area(b, 6);
        lv_obj_add_event_cb(b, on_tab, LV_EVENT_CLICKED, (void *)(intptr_t)KIND[i]);
        F.tab[i] = b;
        F.tab_txt[i] = ui_label(b, TABS[i], UI_W600, 18, UI_WHITE, UI_OPA_T2);
    }
    F.kind = SLOTS_TEMP;
    set_tabs();

    F.chart = ui_chart24_create(card, 1168, 262, &CHART24_FORECAST);
    lv_obj_set_pos(F.chart, 24, 18 + 40 + 14);
}

/* caption + big value block anchored 20 px above the card bottom */
static lv_obj_t *corner_value(lv_obj_t *card, int32_t x, const char *cap)
{
    lv_obj_t *c = ui_col(card, 0, LV_FLEX_ALIGN_START);
    ui_label(c, cap, UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_t *v = ui_label(c, "--:--", UI_W600, 30, UI_WHITE, LV_OPA_COVER);
    lv_obj_align(c, LV_ALIGN_BOTTOM_LEFT, x, -20);
    return v;
}

static void build_sun_moon(lv_obj_t *t)
{
    lv_obj_t *sc = ui_card(t, 32, 620, 600, 148, UI_OPA_GLASS, UI_RADIUS);
    lv_obj_t *cl = ui_card_label(sc, &img_li_sunrise_20, "Daylight");
    lv_obj_set_pos(cl, 24, 18);
    F.sun_cap = lv_obj_get_child(cl, -1);
    F.rise = corner_value(sc, 24, "Sunrise");
    F.arc = ui_sunarc(sc, 170, 14, 260, 104);
    F.set = corner_value(sc, 450, "Sunset");
    F.len = ui_label(sc, "", UI_W500, 16, UI_WHITE, UI_OPA_T2);
    lv_obj_align(F.len, LV_ALIGN_TOP_RIGHT, -24, 20);

    lv_obj_t *mc = ui_card(t, 648, 620, 600, 148, UI_OPA_GLASS, UI_RADIUS);
    cl = ui_card_label(mc, &img_li_moon_20, "Moon");
    lv_obj_set_pos(cl, 24, 18);
    F.moon_cap = lv_obj_get_child(cl, -1);
    lv_obj_t *r = ui_row(mc, 20, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_pos(r, 24, 52);
    F.moon = ui_moon(r, 0, 0, 80);
    lv_obj_t *c = ui_col(r, 4, LV_FLEX_ALIGN_START);
    F.moon_name = ui_label(c, "", UI_W600, 28, UI_WHITE, LV_OPA_COVER);
    F.moon_sub = ui_label(c, "", UI_W500, 20, UI_WHITE, UI_OPA_T2);
}

void ui_forecast_create(lv_obj_t *tile)
{
    /* after the date: how old the forecast is, only while OWM is unreachable */
    F.head = ui_label(ui_topbar(tile, &img_li_calendar_24, "Forecast", true), "", UI_W600, 22, UI_WARN, LV_OPA_COVER);
    build_days(tile);
    build_chart(tile);
    build_sun_moon(tile);

    /* debug: UI_DAY=n selects a day, UI_TAB=0..3 a chart tab (snapshots without touch) */
    const char *dv = ui_env("UI_DAY"), *tv = ui_env("UI_TAB");
    if (dv) F.sel = atoi(dv);
    if (tv && atoi(tv) >= 0 && atoi(tv) < NTABS) { F.kind = (slots_kind_t)atoi(tv); set_tabs(); }
}

/* ---------------------------------------------------------------- update */
void ui_forecast_update(const ui_state_t *s)
{
    const wx_snapshot_t *w = &s->wx;
    char b[64];
    F.last = s;
    /* OWM unreachable: the forecast stays (still the best guess) but says how old it is */
    lv_obj_set_hidden(F.head, s->wx_live);
    if (!s->wx_live) {
        char t[16];
        ui_fmt_hm(w->updated, t, sizeof(t));
        if (w->ok) lv_label_set_text_fmt(F.head, "Updated %s", t);
        else lv_label_set_text(F.head, "No forecast yet");
    }

    for (int i = 0; i < NDAYS; i++) {
        bool ok = i < s->n_days;
        lv_obj_set_hidden(F.day[i].card, !ok && w->ok);
        lv_obj_set_hidden(F.day[i].pop, !ok);
        lv_obj_set_hidden(F.day[i].drop, !ok);
        if (!ok) {                                  /* no forecast yet: five "?" cards */
            ui_day_label(s->now, i, b, sizeof(b));
            lv_label_set_text(F.day[i].name, b);
            lv_label_set_text(F.day[i].date, "");
            lv_image_set_src(F.day[i].icon, WX64[UI_WX_UNKNOWN]);
            lv_label_set_text(F.day[i].hi, "--");
            lv_label_set_text(F.day[i].lo, "");
            lv_label_set_text(F.day[i].cond, "No forecast");
            continue;
        }
        const ui_day_t *d = &s->days[i];
        lv_label_set_text(F.day[i].name, d->name);
        struct tm tm;
        time_t t = s->now + (time_t)i * 86400;
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        snprintf(b, sizeof(b), "%d %s", tm.tm_mday, MO[tm.tm_mon]);
        lv_label_set_text(F.day[i].date, b);
        bool wet = d->pop >= 30;
        snprintf(b, sizeof(b), "%u%%", d->pop);
        lv_label_set_text(F.day[i].pop, b);
        lv_obj_set_style_text_color(F.day[i].pop, lv_color_hex(wet ? UI_RAIN : UI_WHITE), 0);
        lv_obj_set_style_text_opa(F.day[i].pop, wet ? LV_OPA_COVER : UI_OPA_T3, 0);
        lv_obj_set_style_image_recolor(F.day[i].drop, lv_color_hex(wet ? UI_RAIN : UI_WHITE), 0);
        lv_obj_set_style_image_opa(F.day[i].drop, wet ? LV_OPA_COVER : UI_OPA_T3, 0);
        lv_image_set_src(F.day[i].icon, WX64[d->icon]);
        snprintf(b, sizeof(b), "%d\xC2\xB0", d->hi);
        lv_label_set_text(F.day[i].hi, b);
        snprintf(b, sizeof(b), "%d\xC2\xB0", d->lo);
        lv_label_set_text(F.day[i].lo, b);
        lv_label_set_text(F.day[i].cond, ui_wx_cond_name(d->cond, true));
    }

    if (F.sel >= s->n_days) F.sel = 0;          /* the selected day has rolled out of the forecast */
    update_chart();
}
