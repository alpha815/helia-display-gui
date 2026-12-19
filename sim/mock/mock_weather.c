/*
 * mock_weather.c  -  Simulated weather forecast
 */

#include "weather_model.h"
#include "platform_hooks.h"
#include "mock_fixture.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { C_CLEAR = 800, C_PARTLY = 802, C_CLOUDY = 804, C_RAIN = 500, C_SHOWERS = 521,
       C_THUNDER = 211, C_SNOW = 600, C_FOG = 741, C_HAZE = 721 };

#define DAYS 6
/* per local day, slots 00 03 06 09 12 15 18 21 */
static const struct { float t[8]; uint16_t c[8]; uint8_t pop[8]; } FC[DAYS] = {
    /* Sun 6: fixture day */
    {{6.5f, 5.8f, 5.2f, 6.4f, 9.2f, 9.8f, 7.6f, 6.8f},
     {C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_CLEAR, C_CLEAR, C_CLEAR},
     {0, 0, 0, 1, 1, 0, 0, 2}},
    /* Mon 7: light rain early */
    {{6.5f, 6.2f, 6.0f, 7.0f, 8.8f, 9.0f, 7.8f, 7.0f},
     {C_PARTLY, C_CLOUDY, C_RAIN, C_PARTLY, C_RAIN, C_CLOUDY, C_CLOUDY, C_PARTLY},
     {5, 20, 39, 10, 45, 30, 15, 5}},
    /* Tue 8 */
    {{6.4f, 5.6f, 5.0f, 6.6f, 9.0f, 9.4f, 7.6f, 6.4f},
     {C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_CLEAR, C_CLEAR},
     {5, 5, 10, 10, 5, 5, 0, 0}},
    /* Wed 9 */
    {{5.6f, 4.4f, 3.6f, 5.2f, 8.4f, 8.8f, 6.4f, 5.0f},
     {C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR},
     {0, 0, 0, 0, 0, 0, 0, 0}},
    /* Thu 10 */
    {{4.4f, 3.4f, 2.8f, 4.6f, 8.0f, 8.4f, 6.0f, 4.8f},
     {C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR, C_CLEAR},
     {0, 0, 0, 0, 0, 0, 0, 0}},
    /* Fri 11 */
    {{4.6f, 4.0f, 3.8f, 5.4f, 8.6f, 9.0f, 7.4f, 6.6f},
     {C_CLEAR, C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY, C_PARTLY},
     {0, 5, 5, 10, 10, 10, 5, 5}},
};

/* SIM_WX themes: condition, temperature and the moment to show */
static const struct { const char *name; uint16_t cond; float temp; int hh, mm; } THEMES[] = {
    {"clear-day", C_CLEAR, 10, 13, 20},    {"partly-day", C_PARTLY, 8, 11, 8},   {"cloudy-day", C_CLOUDY, 7, 12, 40},
    {"rain-day", C_RAIN, 6, 10, 15},       {"storm-day", C_THUNDER, 9, 13, 5},   {"fog-day", C_FOG, 3, 8, 40},
    {"haze-day", C_HAZE, 7, 13, 30},       {"snow-day", C_SNOW, -1, 9, 30},      {"dawn", C_CLEAR, 3, 7, 45},
    {"dusk", C_CLEAR, 7, 15, 58},          {"clear-night", C_CLEAR, 4, 22, 15},  {"partly-night", C_PARTLY, 5, 23, 5},
    {"cloudy-night", C_CLOUDY, 6, 21, 40}, {"rain-night", C_RAIN, 6, 2, 30},
};

static int theme_index(void)
{
    const char *w = mock_sim_wx();
    if (!w) return -1;
    for (size_t i = 0; i < sizeof(THEMES) / sizeof(THEMES[0]); i++)
        if (!strcmp(w, THEMES[i].name)) return (int)i;
    return -1;
}

int mock_sim_wx_minute(void)
{
    int i = theme_index();
    return i < 0 ? -1 : THEMES[i].hh * 60 + THEMES[i].mm;
}

float mock_sim_wx_temp(void)
{
    int i = theme_index();
    return i < 0 ? NAN : THEMES[i].temp;
}

static const char *cond_text(uint16_t id)
{
    switch (id) {
    case C_CLEAR:   return "Clear";
    case C_PARTLY:  return "Partly cloudy";
    case C_CLOUDY:  return "Overcast";
    case C_RAIN:    return "Light rain";
    case C_SHOWERS: return "Showers";
    case C_THUNDER: return "Thunderstorm";
    case C_SNOW:    return "Light snow";
    case C_FOG:     return "Fog";
    case C_HAZE:    return "Haze";
    default:        return "Cloudy";
    }
}

static float uv_at(time_t t, uint16_t cond, time_t sunrise, time_t sunset)
{
    const double len = (double)(sunset - sunrise), m = fmod((double)(t - sunrise), 86400.0);
    if (m < 0 || m >= len) return 0;
    const float sky = cond == C_CLEAR ? 1.0f : cond == 801 ? 0.9f : cond == 802 ? 0.75f
                    : cond >= 803 && cond <= 804 ? 0.45f : cond >= 700 && cond < 800 ? 0.6f : 0.3f;
    const float s = sinf((float)(3.14159265 * m / len));
    const char *e = getenv("SIM_UV");                       /* SIM_UV=high: a summer sun (peak ~10); none: no UV */
    const float peak = e && !strcmp(e, "high") ? 10.5f : 1.0f;
    return roundf(peak * powf(s, 1.6f) * sky * 10) / 10;
}

static uint8_t pm_aqi(float pm) { return pm < 30 ? 1 : pm < 60 ? 2 : pm < 125 ? 3 : pm < 180 ? 4 : 5; }
static float pm_at(time_t t)
{
    const double h = mock_minute_of_day(t) / 60.0;
    const int d = mock_day_index(t);
    float pm = 14 + 6 * cosf((float)(2 * 3.14159265 * (h - 3) / 24)) + 3 * sinf(d * 1.3f);
    /* SIM_AREA_AQI=1..5: the area air level */
    const char *e = getenv("SIM_AREA_AQI");
    if (e && atoi(e) >= 1 && atoi(e) <= 5) {
        static const float MID[6] = {0, 18, 45, 95, 150, 230};
        pm += MID[atoi(e)] - 11;
    }
    return fmaxf(5, pm);
}

/* slot k = hourly steps from the fixture midnight (k = 0 .. DAYS*24-1); the table is 3-hourly */
#define HOURS (DAYS * 24)
static float tbl_t(int k3) { k3 = k3 < DAYS * 8 ? k3 : DAYS * 8 - 1; return FC[k3 / 8].t[k3 % 8]; }
static float tbl_pop(int k3) { k3 = k3 < DAYS * 8 ? k3 : DAYS * 8 - 1; return FC[k3 / 8].pop[k3 % 8]; }
static void fill_slot(int k, wx_slot_t *s, time_t sunrise, time_t sunset)
{
    const int k3 = k / 3, d = k3 / 8, j = k3 % 8;
    const float f = (float)(k % 3) / 3.0f, kf = (float)k / 3.0f;
    s->dt = mock_fixture_midnight() + (time_t)k * 3600;           /* DST-free December */
    s->temp = tbl_t(k3) + f * (tbl_t(k3 + 1) - tbl_t(k3));
    s->feels = s->temp - (s->temp > 12 ? 1.0f : 2.0f);
    s->cond_id = FC[d].c[j];
    s->pop = (uint8_t)lroundf(tbl_pop(k3) + f * (tbl_pop(k3 + 1) - tbl_pop(k3)));
    s->rain_mm = s->cond_id == C_RAIN ? (0.4f + s->pop / 100.0f) / 3 : 0;   /* per hour */
    s->wind_kmh = 8 + 4 * sinf(kf * 0.9f);
    s->pressure = 1017 + 2 * sinf(kf * 0.4f);
    /* north-westerly backing to the south-west in the afternoons, westerly on Monday's rain */
    float wd = 315 + 60 * sinf(kf * 0.7f) + (d == 1 ? -70 : 0);
    s->wind_deg = (uint16_t)fmodf(wd + 720, 360);
    s->hum = (uint8_t)fminf(98, fmaxf(25, 96 - 4 * (s->temp - 6)));
    double m = fmod((double)(s->dt - sunrise) / 60.0, 1440.0);
    s->day = m >= 0 && m < (double)(sunset - sunrise) / 60.0;
    s->uv = uv_at(s->dt + 1800, s->cond_id, sunrise, sunset);     /* the hour's middle */
    s->pm25 = roundf(pm_at(s->dt + 1800));
    s->aqi = pm_aqi(s->pm25);
}

esp_err_t weather_get(wx_snapshot_t *out)
{
    memset(out, 0, sizeof(*out));
    if (sim_source("owm") < 3 || !location_cfg_load(NULL)) return ESP_OK;   /* no forecast yet: ok = false */
    const time_t now = platform_time(), mid0 = mock_fixture_midnight();
    struct tm tm;
    mock_localtime(now, &tm);
    const time_t today = now - (tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec);

    out->ok = true;
    out->updated = now - (mock_offline("owm") ? 2 * 3600 : 3 * 60);
    location_t loc;
    location_cfg_load(&loc);
    snprintf(out->place, sizeof(out->place), "%s", loc.name);
#if defined(_WIN32)
    { long tz; _get_timezone(&tz); out->utc_offset_s = (int32_t)-tz; }
#elif defined(__NEWLIB__)
    {   /* newlib (ESP-IDF) has no tm_gmtoff: read the UTC fields back as local time */
        struct tm g;
        gmtime_r(&now, &g);
        g.tm_isdst = tm.tm_isdst;
        out->utc_offset_s = (int32_t)(now - mktime(&g));
    }
#else
    out->utc_offset_s = (int32_t)tm.tm_gmtoff;
#endif
    out->sunrise = today + 7 * 3600 + 51 * 60;
    out->sunset = today + 15 * 3600 + 53 * 60;
    /* early December: sunrise ~55 s later each day, sunset ~15 s earlier */
    for (int k = 0; k < WX_SUN_DAYS; k++) {
        out->sun[k].rise = out->sunrise + (time_t)k * (86400 + 55);
        out->sun[k].set = out->sunset + (time_t)k * (86400 - 15);
    }
    out->n_sun = WX_SUN_DAYS;

    /* forecast: first slot after now, until the table ends */
    int k0 = (int)floor((double)(now - mid0) / 3600) + 1;
    if (k0 < 0) k0 = 0;
    for (int k = k0; k < HOURS && out->n < WX_SLOTS_MAX; k++)
        fill_slot(k, &out->slot[out->n++], out->sunrise, out->sunset);

    /* current: interpolate the slots around now (11:08 on the fixture day gives 8 °C) */
    int kb = k0 - 1;
    if (kb < 0) kb = 0;
    if (kb > HOURS - 2) kb = HOURS - 2;
    wx_slot_t a, b;
    fill_slot(kb, &a, out->sunrise, out->sunset);
    fill_slot(kb + 1, &b, out->sunrise, out->sunset);
    float f = fminf(1, fmaxf(0, (float)(now - a.dt) / (float)(b.dt - a.dt)));
    out->now = a;
    out->now.dt = now - 3 * 60;
    out->now.temp = roundf(a.temp + f * (b.temp - a.temp));
    out->now.feels = out->now.temp - 1;
    out->now.pop = 0;
    out->now.rain_mm = 0;
    out->now.wind_kmh = 8;
    out->now.wind_deg = 315;
    out->now.pressure = 1017;
    out->now.hum = 82;
    out->now.day = now >= out->sunrise && now < out->sunset;

    int th = theme_index();
    if (th >= 0) {
        out->now.cond_id = THEMES[th].cond;
        out->now.temp = THEMES[th].temp;
        out->now.feels = THEMES[th].temp - 1;
        if (THEMES[th].cond == C_RAIN || THEMES[th].cond == C_THUNDER) out->now.rain_mm = 0.8f;
    }
    snprintf(out->cond_text, sizeof(out->cond_text), "%s", cond_text(out->now.cond_id));
    out->now.uv = uv_at(now, out->now.cond_id, out->sunrise, out->sunset);
    if (out->n && getenv("SIM_UV") && !strcmp(getenv("SIM_UV"), "none")) {   /* a provider without UV */
        out->now.uv = NAN;
        for (int i = 0; i < out->n; i++) out->slot[i].uv = NAN;
    }

    out->air.ok = true;     /* area air at the fixture: "Good" */
    out->air.aqi = 1;
    out->air.pm25 = 11;
    const char *ea = getenv("SIM_AREA_AQI");
    if (ea && atoi(ea) >= 1 && atoi(ea) <= 5) {
        out->air.aqi = (uint8_t)atoi(ea);
        out->air.pm25 = roundf(pm_at(now));
    }
    out->now.aqi = 0;
    out->now.pm25 = NAN;
    return ESP_OK;
}

/* Open-Meteo: no key */
void weather_get_status(wx_status_t *out)
{
    memset(out, 0, sizeof(*out));
    const time_t now = platform_time();
    snprintf(out->provider, sizeof(out->provider), "Open-Meteo");
    snprintf(out->host, sizeof(out->host), "api.open-meteo.com");
    out->place_set = location_cfg_load(NULL);
    out->poll_s = 600;
    if (!out->place_set) snprintf(out->last_error, sizeof(out->last_error), "No place chosen");
    else if (mock_offline("owm")) snprintf(out->last_error, sizeof(out->last_error), "No answer from %s", out->host);
    out->last_ok = !out->place_set ? 0 : now - (mock_offline("owm") ? 2 * 3600 : 3 * 60);
    if (sim_firstboot() && out->place_set) {
        wifi_status_t w;
        wifi_get_status(&w);
        out->last_ok = sim_source("owm") >= 3 ? now : 0;
        if (!w.connected) snprintf(out->last_error, sizeof(out->last_error), "No network yet");
    }
}
