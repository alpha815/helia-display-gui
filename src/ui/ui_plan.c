/*
 * ui_plan.c  -  "For your day" tips on Home
 */
#include "ui_plan.h"
#include "ui_comp.h"
#include "ui_theme.h"
#include "platform_hooks.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TRIP_S (30 * 60)
#define WET_POP 40

#define RAIN_ACT 0x4C9BFF

static const struct { const lv_image_dsc_t *icon; const char *name; uint32_t rgb; } KIND[PT_COUNT] = {
    [PT_RAIN]    = {&img_li_umbrella_22, "Umbrella", 0x9ED2FF},
    [PT_WEAR]    = {&img_li_shirt_22, "Wear", 0xF4B6D8},
    [PT_MASK]    = {&img_li_mask_22, "Mask", 0xA8E6CF},
    [PT_SUN]     = {&img_li_sun_22, "Sun", 0xFFE08A},
    [PT_LAUNDRY] = {&img_li_shirt_22, "Laundry", 0xF7C948},
    [PT_AIRING]  = {&img_li_window_22, "Airing", 0xA8E6CF},          /* calm: not the Poor air orange */
    [PT_OUTDOOR] = {&img_li_sun_22, "Outdoors", 0xFFE08A},
    [PT_SKY]     = {&img_li_rain_22, "Rain", 0x9ED2FF},
    [PT_TONIGHT] = {&img_li_moon_22, "Tonight", 0xC9B6FF},
};
const lv_image_dsc_t *ui_plan_icon(plan_kind_t k) { return KIND[k].icon; }
const char *ui_plan_name(plan_kind_t k) { return KIND[k].name; }
uint32_t ui_plan_rgb(plan_kind_t k) { return KIND[k].rgb; }

/* ---------------------------------------------------------------- days */
static uint32_t ymd(time_t t)
{
    struct tm tm;
    ui_local(t, &tm);
    return (uint32_t)(tm.tm_year + 1900) * 10000u + (uint32_t)(tm.tm_mon + 1) * 100u + (uint32_t)tm.tm_mday;
}
static bool is_work(const week_cfg_t *c, time_t day)
{
    struct tm tm;
    ui_local(day + 12 * 3600, &tm);                  /* midday: safe from a DST hour */
    bool w = (c->work_days >> tm.tm_wday) & 1;
    if (c->swap_day && c->swap_day == ymd(day + 12 * 3600)) w = !w;
    return w;
}

void ui_plan_swap(time_t day)
{
    week_cfg_t c;
    week_cfg_load(&c);
    const uint32_t d = ymd(day + 12 * 3600);
    c.swap_day = c.swap_day == d ? 0 : d;
    week_cfg_save(&c);
}

/* ---------------------------------------------------------------- hours
 * forecast for the hours overlapping [a, b); "now" covers the running hour */
typedef struct {
    int    n, hum_n;
    float  tmin, tmax, wmax, uvmax, hum;
    int    pop;                 /* highest chance */
    time_t wet_at;              /* the first hour with rain likely (WET_POP) or in it, 0 = none */
    bool   rainy;               /* an hour with rain likely (≥ 50 %) or forecast / falling (≥ 0.2 mm) */
    uint8_t aqi;                /* worst area air, 0 = unknown */
} hours_t;

static void add(hours_t *h, const wx_slot_t *sl, time_t at, uint8_t aqi)
{
    h->n++;
    h->tmin = fminf(h->tmin, sl->temp);
    h->tmax = fmaxf(h->tmax, sl->temp);
    h->wmax = fmaxf(h->wmax, sl->wind_kmh);
    if (isfinite(sl->uv)) h->uvmax = fmaxf(h->uvmax, sl->uv);
    h->hum += sl->hum;
    h->hum_n++;
    if (sl->pop > h->pop) h->pop = sl->pop;
    const bool rain = sl->rain_mm >= 0.2f;              /* a chance can be low while the model rains */
    if (!h->wet_at && (sl->pop >= WET_POP || rain)) h->wet_at = at;
    if (sl->pop >= 50 || rain) h->rainy = true;
    if (aqi > h->aqi) h->aqi = aqi;
}

static void hours(const ui_state_t *s, time_t a, time_t b, hours_t *h)
{
    const wx_snapshot_t *w = &s->wx;
    memset(h, 0, sizeof(*h));
    h->tmin = INFINITY;
    h->tmax = h->wmax = -INFINITY;
    h->uvmax = -1;
    if (!w->ok || b <= a) return;
    const time_t first = w->n ? w->slot[0].dt : s->now + 3600;
    if (a < first && b > s->now) {                                   /* this hour */
        wx_slot_t now = w->now;
        if (w->n) now.pop = w->slot[0].pop;                          /* "now" has no chance of its own */
        add(h, &now, s->now, w->air.ok ? w->air.aqi : 0);
    }
    for (int i = 0; i < w->n; i++) {
        const wx_slot_t *sl = &w->slot[i];
        if (sl->dt + 3600 > a && sl->dt < b) add(h, sl, sl->dt, sl->aqi ? sl->aqi : (w->air.ok ? w->air.aqi : 0));
    }
    if (h->hum_n) h->hum /= (float)h->hum_n;
}

/* wind chill; above 20 °C no difference worth a word */
static float feel_out(float t, float wind)
{
    if (t > 20 || wind < 5) return t;
    const float k = powf(wind, 0.16f);
    return fminf(t, 13.12f + 0.6215f * t - 11.37f * k + 0.3965f * t * k);
}

static void set(plan_tip_t *t, plan_kind_t k, uint32_t accent, const char *fmt, const char *arg)
{
    t->kind = k;
    t->accent = accent;
    snprintf(t->text, sizeof(t->text), fmt, arg);
}

#define uv_band ui_wx_uv_band

/* ---------------------------------------------------------------- tips */
static void trip_tips(const ui_state_t *s, const week_cfg_t *c, time_t d, bool to_work, plan_tip_t *t)
{
    hours_t out, back;
    const time_t lv = d + c->leave_min * 60, hm = d + c->home_min * 60;
    hours(s, lv, lv + TRIP_S, &out);
    if (!to_work) out.n = 0;
    hours(s, hm - TRIP_S, hm, &back);
    if (!out.n && !back.n) {                                          /* no forecast for them */
        for (int i = 0; i < 3; i++) set(&t[i], (plan_kind_t)(PT_RAIN + i), 0, "%s", "--");
        set(&t[3], PT_SUN, 0, "%s", "--");
        return;
    }
    const int pop_out = out.n ? out.pop : -1, pop_back = back.n ? back.pop : -1;
    if (out.n && out.rainy) set(&t[0], PT_RAIN, RAIN_ACT, "%s", "Take it");
    else if (back.n && back.rainy) set(&t[0], PT_RAIN, RAIN_ACT, "%s", out.n ? "Way home" : "Take it");
    else if (pop_out >= 30 || pop_back >= 30) set(&t[0], PT_RAIN, 0, "%s", "Pack it");
    else set(&t[0], PT_RAIN, 0, "%s", "Not needed");

    float feel = INFINITY, hot = -INFINITY;
    if (out.n) { feel = fminf(feel, feel_out(out.tmin, out.wmax)); hot = fmaxf(hot, out.tmax); }
    if (back.n) { feel = fminf(feel, feel_out(back.tmin, back.wmax)); hot = fmaxf(hot, back.tmax); }
    set(&t[1], PT_WEAR, 0, "%s", hot >= 35 ? "Stay cool" : feel < 3 ? "Winter coat" : feel < 8 ? "Warm jacket"
                                 : feel < 14 ? "Jacket" : feel < 20 ? "Light jacket" : "No jacket");

    const uint8_t aqi = out.aqi > back.aqi ? out.aqi : back.aqi;
    if (!aqi) set(&t[2], PT_MASK, 0, "%s", "--");
    else if (aqi >= 4) set(&t[2], PT_MASK, ui_wx_air_rgb(aqi), "%s", "Wear one");
    else if (aqi == 3) set(&t[2], PT_MASK, 0, "%s", "Good idea");
    else set(&t[2], PT_MASK, 0, "%s", "Not needed");

    const float uv = fmaxf(out.uvmax, back.uvmax);
    const int band = uv_band(uv);
    if (uv < 0) set(&t[3], PT_SUN, 0, "%s", "--");                   /* the provider has no UV */
    else set(&t[3], PT_SUN, band >= 2 ? UI_RAMP_SUN[band] : 0, "%s", band >= 3 ? "Cover up" : band ? "Sunscreen" : "Not needed");
}

static void tonight_tip(const ui_state_t *s, plan_tip_t *t)
{
    const live_snapshot_t *lv = &s->live;
    if (!lv->ok[M_IN_TEMP]) { set(t, PT_TONIGHT, 0, "%s", "--"); return; }
    const bool bad_out = ui_wx_outdoor_air_bad(&s->wx, lv, s->now);
    const bool stuffy = lv->ok[M_IN_CO2] && lv->v[M_IN_CO2] >= 1000;
    const float in = lv->v[M_IN_TEMP];
    const float out = lv->ok[M_OUT_TEMP] ? lv->v[M_OUT_TEMP] : s->wx.ok ? s->wx.now.temp : NAN;
    if (stuffy) set(t, PT_TONIGHT, 0, "%s", bad_out ? "Air briefly" : "Open window");
    else if (in > 21 && !bad_out && isfinite(out) && out < in - 2) set(t, PT_TONIGHT, 0, "%s", "Open window");
    else if (in > 21) set(t, PT_TONIGHT, 0, "%s", "A bit warm");
    else if (in < 17) set(t, PT_TONIGHT, 0, "%s", "A bit cool");
    else if (bad_out) set(t, PT_TONIGHT, 0, "%s", "Keep closed");
    else set(t, PT_TONIGHT, 0, "%s", "Just right");
}

static void hour_text(time_t t, char *buf, size_t n)
{
    struct tm tm;
    ui_local(t, &tm);
    ui_fmt_hour(tm.tm_hour, buf, n);
}

static void off_tips(const ui_state_t *s, const week_cfg_t *c, time_t d, plan_tip_t *t)
{
    const wx_snapshot_t *w = &s->wx;
    const time_t from = s->now > d ? s->now : d, lf = d + c->laundry_from_min * 60, lt = d + c->laundry_to_min * 60;
    char hh[16], h2[16], b[40];
    if (!w->ok) {
        set(&t[0], PT_LAUNDRY, 0, "%s", "--"); set(&t[1], PT_AIRING, 0, "%s", "--");
        set(&t[2], PT_OUTDOOR, 0, "%s", "--");    set(&t[3], PT_SKY, 0, "%s", "--");
        return;
    }
    /* laundry: out at lf (or now), in at lt */
    hours_t h;
    const time_t ls = from > lf ? from : lf;
    hours(s, ls, lt, &h);
    if (from >= lt) set(&t[0], PT_LAUNDRY, 0, "%s", "Done today");
    else if (h.wet_at && h.wet_at <= ls + 3600) set(&t[0], PT_LAUNDRY, RAIN_ACT, "%s", "Dry indoors");
    else if (h.wet_at) { hour_text(h.wet_at, hh, sizeof(hh)); set(&t[0], PT_LAUNDRY, RAIN_ACT, "In by %s", hh); }
    else if (h.pop >= 30) set(&t[0], PT_LAUNDRY, 0, "%s", "Keep an eye");
    else if (h.wmax >= 25) set(&t[0], PT_LAUNDRY, 0, "%s", "Peg it well");
    else if (h.hum >= 75) set(&t[0], PT_LAUNDRY, 0, "%s", "Dries slowly");
    else set(&t[0], PT_LAUNDRY, 0, "%s", "Dries well");

    /* airing: the cleanest three hours of the area air in the day (09:00-20:00) */
    const time_t as = from > d + 9 * 3600 ? from : d + 9 * 3600, ae = d + 20 * 3600;
    int best = -1, best_aqi = 9, best_pm = 1 << 30, worst = 0, n = 0;
    for (int i = 0; i + 2 < w->n; i++) {
        const wx_slot_t *a = &w->slot[i];
        if (a->dt < as || a->dt + 3 * 3600 > ae || !a->aqi || !a[1].aqi || !a[2].aqi) continue;
        int q = a->aqi, pm = 0;
        for (int k = 0; k < 3; k++) {
            if (a[k].aqi > q) q = a[k].aqi;
            if (a[k].aqi > worst) worst = a[k].aqi;
            pm += isfinite(a[k].pm25) ? (int)a[k].pm25 : 0;
        }
        n++;
        if (q < best_aqi || (q == best_aqi && pm < best_pm)) { best = i; best_aqi = q; best_pm = pm; }
    }
    if (best < 0) {                                                  /* no hourly air: the air now */
        const bool bad = ui_wx_outdoor_air_bad(w, &s->live, s->now);
        set(&t[1], PT_AIRING, bad ? ui_wx_air_rgb(w->air.aqi) : 0, "%s", bad ? "Keep closed" : "Any time");
    } else if (worst <= 2) set(&t[1], PT_AIRING, 0, "%s", "Any time");
    else if (best_aqi >= 4) set(&t[1], PT_AIRING, ui_wx_air_rgb((uint8_t)best_aqi), "%s", "Keep closed");
    else {
        hour_text(w->slot[best].dt, hh, sizeof(hh));
        hour_text(w->slot[best].dt + 3 * 3600, h2, sizeof(h2));
        snprintf(b, sizeof(b), "%s\xE2\x80\x93%s", hh, h2);
        set(&t[1], PT_AIRING, 0, "%s", b);
    }
    (void)n;

    hours(s, lf > from ? lf : from, lt, &h);
    if (!h.n) hours(s, from, d + 18 * 3600, &h);
    const int band = uv_band(h.uvmax);
    if (h.uvmax < 0 && h.n) set(&t[2], PT_OUTDOOR, 0, "%s", h.tmax >= 38 ? "Very hot" : "--");
    else if (!h.n) set(&t[2], PT_OUTDOOR, 0, "%s", "--");
    else if (band >= 3) set(&t[2], PT_OUTDOOR, UI_RAMP_SUN[band], "%s", "Cover up");
    else if (h.tmax >= 38) set(&t[2], PT_OUTDOOR, UI_RAMP_SUN[3], "%s", "Very hot");
    else set(&t[2], PT_OUTDOOR, band >= 2 ? UI_RAMP_SUN[band] : 0, "%s", band ? "Sunscreen" : "Gentle sun");

    /* rain over the rest of the day (until 22:00) */
    hours(s, from, d + 22 * 3600, &h);
    const uint16_t cn = w->now.cond_id;
    const bool wet_now = from == s->now && cn >= 200 && cn < 700;
    if (wet_now) set(&t[3], PT_SKY, RAIN_ACT, "%s", "Raining now");
    else if (h.wet_at) { hour_text(h.wet_at, hh, sizeof(hh)); set(&t[3], PT_SKY, RAIN_ACT, "From %s", hh); }
    else if (h.pop >= 30) set(&t[3], PT_SKY, 0, "%s", "Small chance");
    else set(&t[3], PT_SKY, 0, "%s", "Dry all day");
}

/* ---------------------------------------------------------------- the plan */
void ui_plan(const ui_state_t *s, plan_t *p)
{
    static const char *const WD[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    week_cfg_t c;
    week_cfg_load(&c);
    memset(p, 0, sizeof(*p));
    const time_t d0 = ui_day_start(s->now, 0);
    const int mins = (int)((s->now - d0) / 60);
    struct tm tm;
    if (mins < c.home_min) {                                          /* today */
        p->day = d0;
        p->work = is_work(&c, d0);
        p->mode = !p->work ? PLAN_OFF : mins < c.leave_min ? PLAN_OUT : PLAN_BACK;
    } else {                                                          /* the evening: tomorrow */
        p->day = ui_day_start(s->now, 1);
        p->work = is_work(&c, p->day);
        p->mode = p->work ? PLAN_NEXT_OUT : PLAN_NEXT_OFF;
    }
    ui_local(p->day + 12 * 3600, &tm);
    switch (p->mode) {
    case PLAN_OUT:
        snprintf(p->title, sizeof(p->title), "For your commute");
        trip_tips(s, &c, p->day, true, p->tip);
        break;
    case PLAN_BACK:
        snprintf(p->title, sizeof(p->title), "For the way home");
        trip_tips(s, &c, p->day, false, p->tip);
        break;
    case PLAN_NEXT_OUT:
        snprintf(p->title, sizeof(p->title), "For tomorrow's commute");
        trip_tips(s, &c, p->day, true, p->tip);
        tonight_tip(s, &p->tip[3]);                                   /* tonight matters more than tomorrow's UV */
        break;
    case PLAN_OFF:
        snprintf(p->title, sizeof(p->title), "For your %s", WD[tm.tm_wday]);
        off_tips(s, &c, p->day, p->tip);
        break;
    case PLAN_NEXT_OFF:
        snprintf(p->title, sizeof(p->title), "Plan for %s", WD[tm.tm_wday]);
        off_tips(s, &c, p->day, p->tip);
        break;
    }
}
