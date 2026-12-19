/*
 * ui_wx.c  -  Forecast interpretation (no LVGL)
 */
#include "ui_wx.h"
#include "units.h"
#include "platform_hooks.h"
#include <time.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define M_PI_F 3.14159265358979323846

static void local(time_t t, struct tm *out)
{
#ifdef _WIN32
    localtime_s(out, &t);
#else
    localtime_r(&t, out);
#endif
}
static long day_key(time_t t) { struct tm tm; local(t, &tm); return (tm.tm_year + 1900L) * 1000 + tm.tm_yday; }
static int  hour_of(time_t t) { struct tm tm; local(t, &tm); return tm.tm_hour; }

static bool is_storm(uint16_t c) { return c >= 200 && c < 300; }
static bool is_rain(uint16_t c)  { return (c >= 300 && c < 600 && c != 511); }
static bool is_snow(uint16_t c)  { return (c >= 600 && c < 700) || c == 511; }
static bool is_wet(uint16_t c)   { return is_storm(c) || is_rain(c) || is_snow(c); }

ui_wx_icon_t ui_wx_icon(uint16_t c, bool day)
{
    if (is_storm(c)) return UI_WX_THUNDER;
    if (is_snow(c)) return UI_WX_SNOW;
    if (c >= 520 && c < 600) return day ? UI_WX_SHOWERS : UI_WX_RAIN;
    if (is_rain(c)) return UI_WX_RAIN;
    if (c == 701 || c == 741) return UI_WX_FOG;
    if (c >= 700 && c < 800) return UI_WX_HAZE;
    if (c == 800) return day ? UI_WX_SUN : UI_WX_MOON;
    if (c == 801 || c == 802) return day ? UI_WX_PARTLY_DAY : UI_WX_PARTLY_NIGHT;
    return UI_WX_CLOUDY;
}

bool ui_wx_is_day(const wx_snapshot_t *w, time_t now)
{
    if (!w->sunrise || !w->sunset) {             /* no forecast (yet): the clock says, 06:00-18:00 */
        if (w->ok) return w->now.day;
        if (!platform_time_synced()) return true;
        struct tm tm;
#ifdef _WIN32
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        return tm.tm_hour >= 6 && tm.tm_hour < 18;
    }
    long m = (long)((now - w->sunrise) % 86400);
    if (m < 0) m += 86400;
    return m < (long)(w->sunset - w->sunrise);
}

sky_theme_t ui_wx_theme(const wx_snapshot_t *w, time_t now)
{
    const uint16_t c = w->now.cond_id;
    const bool day = ui_wx_is_day(w, now);
    const bool clearish = c >= 800 && c <= 802;
    /* dawn / dusk: ±40 min around sunrise / sunset, clear or partly cloudy only */
    if (clearish && w->sunrise && w->sunset) {
        long dr = (long)((now - w->sunrise) % 86400), ds = (long)((now - w->sunset) % 86400);
        if (dr > 43200) dr -= 86400;
        if (dr < -43200) dr += 86400;
        if (ds > 43200) ds -= 86400;
        if (ds < -43200) ds += 86400;
        if (labs(dr) <= 40 * 60) return SKY_DAWN;
        if (labs(ds) <= 40 * 60) return SKY_DUSK;
    }
    if (is_storm(c)) return day ? SKY_STORM_DAY : SKY_RAIN_NIGHT;
    if (is_snow(c)) return day ? SKY_SNOW_DAY : SKY_CLOUDY_NIGHT;
    if (is_rain(c)) return day ? SKY_RAIN_DAY : SKY_RAIN_NIGHT;
    if (c == 701 || c == 741) return day ? SKY_FOG_DAY : SKY_CLOUDY_NIGHT;
    if (c >= 700 && c < 800) return day ? SKY_HAZE_DAY : SKY_CLOUDY_NIGHT;
    if (c == 800) return day ? SKY_CLEAR_DAY : SKY_CLEAR_NIGHT;
    if (c == 801 || c == 802) return day ? SKY_PARTLY_DAY : SKY_PARTLY_NIGHT;
    return day ? SKY_CLOUDY_DAY : SKY_CLOUDY_NIGHT;
}

/* precipitation outranks clouds when likely; storm > snow > rain */
static int wet_rank(uint16_t c) { return is_storm(c) ? 3 : is_snow(c) ? 2 : is_rain(c) ? 1 : 0; }

int ui_wx_days(const wx_snapshot_t *w, const metric_stats_t *ot, time_t now, ui_day_t *days, int max)
{
    if (!w->ok) return 0;                                        /* no forecast yet */
    int n = 0;
    long cur = -1;
    int votes[UI_WX_COUNT];
    uint16_t vote_cond[UI_WX_COUNT];      /* a condition id behind each icon, for the day's text */
    int best_wet = 0;
    float hi = -INFINITY, lo = INFINITY;

    for (int i = -1; i < (int)w->n && n <= max; i++) {
        const wx_slot_t *s = i < 0 ? &w->now : &w->slot[i];
        time_t t = i < 0 ? now : s->dt;
        long k = day_key(t);
        if (k != cur) {
            if (n == max) break;
            cur = k;
            ui_day_t *d = &days[n++];
            memset(d, 0, sizeof(*d));
            memset(votes, 0, sizeof(votes));
            best_wet = 0;
            hi = -INFINITY; lo = INFINITY;
            if (n == 1) {
                snprintf(d->name, sizeof(d->name), "Today");
                if (ot && ot->ok) { hi = ot->today_max; lo = ot->today_min; }
            } else {
                struct tm tm;
                local(t, &tm);
                strftime(d->name, sizeof(d->name), "%a", &tm);
            }
        }
        ui_day_t *d = &days[n - 1];
        hi = fmaxf(hi, s->temp);
        lo = fminf(lo, s->temp);
        d->hi = (int)lroundf(u_temp(hi));                       /* shown unit (Settings > Units) */
        d->lo = (int)lroundf(u_temp(lo));
        if (i >= 0 && s->pop > d->pop) d->pop = s->pop;
        int h = hour_of(t);
        if (i < 0 || (h >= 6 && h <= 15)) {
            ui_wx_icon_t ic = ui_wx_icon(s->cond_id, true);
            if (!votes[ic]++) vote_cond[ic] = s->cond_id;
        }
        if (s->pop >= 30 && wet_rank(s->cond_id) > best_wet) {
            best_wet = wet_rank(s->cond_id);
            d->cond = s->cond_id;
        }
        if (best_wet) d->icon = ui_wx_icon(d->cond, true);
        else {
            int b = 0;
            for (int j = 1; j < UI_WX_COUNT; j++) if (votes[j] > votes[b]) b = j;
            d->icon = votes[b] ? (ui_wx_icon_t)b : ui_wx_icon(s->cond_id, true);
            d->cond = votes[b] ? vote_cond[b] : s->cond_id;
        }
    }
    return n;
}

static const char *wet_phrase(uint16_t c)
{
    if (is_storm(c)) return "Thunderstorms";
    if (is_snow(c)) return c == 600 ? "Light snow" : "Snow";
    if (c >= 300 && c < 400) return "Drizzle";
    if (c >= 520) return "Showers";
    if (c == 500) return "Light rain";
    if (c == 501) return "Rain";
    return "Heavy rain";
}

void ui_wx_summary(const wx_snapshot_t *w, const ui_day_t *days, int n, time_t now, char *buf, size_t len)
{
    size_t o = 0;
    buf[0] = 0;
    if (!w->ok) { snprintf(buf, len, "No forecast yet."); return; }
    if (n > 0) {
        if (ui_wx_is_day(w, now))
            o += snprintf(buf + o, len - o, "%s today with a high of %d\xC2\xB0.", w->cond_text, days[0].hi);
        else {
            float lo = INFINITY;
            for (int i = 0; i < w->n && w->slot[i].dt < now + 12 * 3600; i++) lo = fminf(lo, w->slot[i].temp);
            if (isfinite(lo)) o += snprintf(buf + o, len - o, "%s tonight, low of %d\xC2\xB0.", w->cond_text, (int)lroundf(u_temp(lo)));
        }
    }
    for (int i = 0; i < w->n && o < len; i++) {
        const wx_slot_t *s = &w->slot[i];
        if (s->dt > now + 48 * 3600) break;
        if (s->pop < 30 || !is_wet(s->cond_id)) continue;
        char when[32], dn[16];
        struct tm tm;
        local(s->dt, &tm);
        int h = tm.tm_hour;
        if (day_key(s->dt) == day_key(now))
            snprintf(when, sizeof(when), "%s", h < 12 ? "this morning" : h < 18 ? "this afternoon" : "tonight");
        else {
            strftime(dn, sizeof(dn), "%A", &tm);
            if (h < 9) snprintf(when, sizeof(when), "early %s", dn);
            else snprintf(when, sizeof(when), "%s %s", dn, h < 12 ? "morning" : h < 18 ? "afternoon" : "evening");
        }
        snprintf(buf + o, len - o, "%s%s likely %s.", o ? " " : "", wet_phrase(s->cond_id), when);
        return;
    }
    if (o < len) snprintf(buf + o, len - o, "%sDry for the next two days.", o ? " " : "");
}

const char *ui_wx_air_name(uint8_t a)
{
    static const char *const n[] = {"--", "Good", "Fair", "Moderate", "Poor", "Very poor"};
    return n[a <= 5 ? a : 0];
}
uint32_t ui_wx_air_rgb(uint8_t a)
{
    static const uint32_t c[] = {0x8090A0, 0x5BE38F, 0xC7E35B, 0xFFC145, 0xFF8A4C, 0xFF6B5A};
    return c[a <= 5 ? a : 0];
}

bool ui_wx_outdoor_air_bad(const wx_snapshot_t *w, const live_snapshot_t *lv, time_t now)
{
    if (lv->ok[M_OUT_AQI]) return lv->v[M_OUT_AQI] >= 100.5f;            /* our sensor: EPA "Sensitive" and worse */
    return w->air.ok && now - w->updated <= WX_STALE_S && w->air.aqi >= 3; /* OWM: Moderate and worse */
}

int ui_wx_uv_band(float uv)
{
    const int u = (int)lroundf(uv);
    return u >= 11 ? 4 : u >= 8 ? 3 : u >= 6 ? 2 : u >= 3 ? 1 : 0;
}
const char *ui_wx_uv_name(float uv)
{
    static const char *const N[5] = {"Low", "Moderate", "High", "Very high", "Extreme"};
    return N[ui_wx_uv_band(uv)];
}

static const char *const MOOD_NAMES[MOOD_COUNT] = {
    "sunny", "content", "rain", "storm", "fog", "haze", "snow", "cold", "hot", "windy", "sleep", "yawn"};

const char *ui_mood_name(ui_mood_t m) { return m < MOOD_COUNT ? MOOD_NAMES[m] : "?"; }

ui_mood_t ui_mood_from_name(const char *name)
{
    for (int i = 0; name && i < MOOD_COUNT; i++)
        if (!strcmp(name, MOOD_NAMES[i])) return (ui_mood_t)i;
    return MOOD_COUNT;
}

ui_mood_t ui_wx_mood(const wx_snapshot_t *w, const live_snapshot_t *lv, sky_theme_t th)
{
    const uint16_t c = w->now.cond_id;
    const bool night = th == SKY_CLEAR_NIGHT || th == SKY_PARTLY_NIGHT || th == SKY_CLOUDY_NIGHT || th == SKY_RAIN_NIGHT;
    /* no station and no forecast: no temperature (not 0 °C: that would make it shiver) */
    const float temp = lv->ok[M_OUT_TEMP] ? lv->v[M_OUT_TEMP] : w->ok ? w->now.temp : NAN;
    const bool gauge_rain = lv->ok[M_OUT_RAIN] && lv->v[M_OUT_RAIN] > 0;
    if (night) return MOOD_SLEEP;
    if (is_storm(c) || c == 771 || c == 781) return MOOD_STORM;
    if (is_snow(c)) return MOOD_SNOW;
    if (is_rain(c) || gauge_rain) return MOOD_RAIN;
    if (temp >= 35) return MOOD_HOT;
    if (temp <= 6) return MOOD_COLD;
    if (c == 711 || c == 721 || c == 731 || c == 751 || c == 761 || (w->air.ok && w->air.aqi >= 4)) return MOOD_HAZE;
    if (c == 701 || c == 741) return MOOD_FOG;
    if ((lv->ok[M_OUT_WIND] && lv->v[M_OUT_WIND] >= 30) || (lv->ok[M_OUT_GUST] && lv->v[M_OUT_GUST] >= 40)) return MOOD_WINDY;
    if (th == SKY_DAWN) return MOOD_YAWN;
    if (th == SKY_CLEAR_DAY || th == SKY_PARTLY_DAY) return MOOD_SUNNY;
    return MOOD_CONTENT;
}

float ui_wx_sun_frac(const wx_snapshot_t *w, time_t now)
{
    if (!w->sunrise || w->sunset <= w->sunrise) return 0.5f;
    float f = (float)(now - w->sunrise) / (float)(w->sunset - w->sunrise);
    return f < 0 ? 0 : f > 1 ? 1 : f;
}

const char *ui_wx_cond_name(uint16_t c, bool day)
{
    if (is_storm(c)) return "Thunderstorm";
    if (c >= 600 && c < 700) return c == 600 ? "Light snow" : c == 602 ? "Heavy snow" : "Snow";
    if (c >= 300 && c < 400) return "Drizzle";
    if (c >= 520 && c < 600) return "Showers";
    if (c == 511) return "Freezing rain";
    if (c == 500) return "Light rain";
    if (c == 501) return "Rain";
    if (c >= 502 && c < 600) return "Heavy rain";
    if (c == 701 || c == 741) return "Fog";
    if (c >= 700 && c < 800) return "Haze";
    if (c == 800) return day ? "Sunny" : "Clear";
    if (c == 801 || c == 802) return "Partly cloudy";
    if (c == 803) return "Cloudy";
    return "Overcast";
}

void ui_wx_moon(time_t t, ui_moon_t *o)
{
    const double syn = 29.530588853, ref = 947182440.0;        /* new moon 2000-01-06 18:14 UTC */
    double age = fmod(((double)t - ref) / 86400.0, syn);
    if (age < 0) age += syn;
    o->illum = (float)(50 * (1 - cos(2 * M_PI_F * age / syn)));
    o->waning = age > syn / 2;
    static const char *const N[] = {"New moon", "Waxing crescent", "First quarter", "Waxing gibbous", "Full moon",
                                    "Waning gibbous", "Last quarter", "Waning crescent", "New moon"};
    o->name = N[(int)floor(age / syn * 8 + 0.5)];
    if (o->waning) { o->next = "New moon"; o->next_days = (int)lround(syn - age); }
    else { o->next = "Full moon"; o->next_days = (int)lround(syn / 2 - age); }
}
