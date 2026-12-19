/*
 * ui_wx.h  -  Weather-derived display values (LVGL-free)
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <time.h>
#include "weather_model.h"
#include "climate_model.h"
#include "ui_sky.h"
#include "assets/ui_assets.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char         name[12];   /* "Today", "Mon" */
    ui_wx_icon_t icon;
    uint16_t     cond;
    int          hi, lo;           /* rounded, in the shown temperature unit */
    uint8_t      pop;
} ui_day_t;

/* weather buddy moods */
typedef enum {
    MOOD_SUNNY, MOOD_CONTENT, MOOD_RAIN, MOOD_STORM, MOOD_FOG, MOOD_HAZE,
    MOOD_SNOW, MOOD_COLD, MOOD_HOT, MOOD_WINDY, MOOD_SLEEP, MOOD_YAWN, MOOD_COUNT
} ui_mood_t;

ui_wx_icon_t ui_wx_icon(uint16_t cond_id, bool day);
bool         ui_wx_is_day(const wx_snapshot_t *w, time_t now);
sky_theme_t  ui_wx_theme(const wx_snapshot_t *w, time_t now);

/* Up to max days starting today. Today's high/low include what the station
 * already measured (out_temp: climate stats of M_OUT_TEMP, may be NULL). */
int  ui_wx_days(const wx_snapshot_t *w, const metric_stats_t *out_temp, time_t now, ui_day_t *days, int max);

/* "Partly cloudy today with a high of 21°. Light rain likely early Monday." */
void ui_wx_summary(const wx_snapshot_t *w, const ui_day_t *days, int n, time_t now, char *buf, size_t len);

/* plain condition name for a day / slot: "Sunny", "Partly cloudy", "Light rain" */
const char *ui_wx_cond_name(uint16_t cond_id, bool day);

/* moon phase from the date (mean synodic month, ±0.5 day) */
typedef struct {
    float       illum;        /* 0..100 % */
    bool        waning;
    const char *name;         /* "Waning crescent" */
    const char *next;         /* "New moon" / "Full moon" */
    int         next_days;    /* days until it */
} ui_moon_t;
void ui_wx_moon(time_t t, ui_moon_t *out);

/* OWM air index 1..5 → "Moderate" and its dot colour */
const char *ui_wx_air_name(uint8_t aqi);
uint32_t    ui_wx_air_rgb(uint8_t aqi);

/* Mood, first match wins: night → sleep, storm, snow, rain, hot ≥ 35 °C, cold ≤ 6 °C,
 * haze (7xx or air ≥ Poor), fog, windy (≥ 30 km/h or gust ≥ 40), dawn → yawn,
 * clear/partly day → sunny, else content. No forecast: day 06:00-18:00 by the clock. */
ui_mood_t   ui_wx_mood(const wx_snapshot_t *w, const live_snapshot_t *live, sky_theme_t theme);
const char *ui_mood_name(ui_mood_t m);
ui_mood_t   ui_mood_from_name(const char *name);      /* MOOD_COUNT if unknown */
/* 0 at sunrise .. 1 at sunset (clamped): the head follows the sun */
float       ui_wx_sun_frac(const wx_snapshot_t *w, time_t now);

/* outdoor air too poor to open windows freely: our sensor when it reports, else OWM (if fresh) */
bool ui_wx_outdoor_air_bad(const wx_snapshot_t *w, const live_snapshot_t *lv, time_t now);

/* UV index, WHO bands: 0 low 0-2, 1 moderate 3-5, 2 high 6-7, 3 very high 8-10, 4 extreme 11+
 * (colours: UI_RAMP_SUN[band]) */
int         ui_wx_uv_band(float uv);
const char *ui_wx_uv_name(float uv);        /* "Moderate" */

#ifdef __cplusplus
}
#endif
