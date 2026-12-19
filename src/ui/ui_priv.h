/*
 * ui_priv.h  -  Shared GUI internals
 */
#pragma once
#include "lvgl.h"
#include "climate_model.h"
#include "weather_model.h"
#include "ui_wx.h"
#include "ui_chart24.h"
#include "metric_defs.h"
#include "units.h"
#include "air_alert.h"

#define UI_PAGES 5      /* Home, Forecast, Outside, Bedroom, and Settings (left of Home) */

/* everything a page shows, refreshed together */
typedef struct {
    time_t          now;
    wx_snapshot_t   wx;
    live_snapshot_t live;            /* ok[m] = current (fresh) only; offline values stay in v[] for grey display */
    uint8_t         q[M_COUNT];      /* ui_q_t per metric */
    uint8_t         src_down;        /* bit per metric_src_t with a metric gone offline */
    bool            db_down;         /* the database itself is unreachable */
    bool            wx_live;         /* OWM refreshed within WX_STALE_S */
    /* bedroom indoor AQI through the alert rail; status and alert follow its confirmed level */
    alert_state_t   aqi_rail;
    int8_t          room_lvl;        /* confirmed AQI level (L_AQI index), -1 = offline / no data */
    int8_t          room_m;          /* what drives it, for wording: index in UI_ROOM_AIR */
    metric_stats_t  st_out_temp, st_press;
    metric_stats_t  st[M_COUNT];     /* per-metric today / 24 h ago / 3 h ago */
    ui_day_t        days[6];
    int             n_days;
    sky_theme_t     theme;
    /* last night's CO2, 15-min points */
    float           night_co2[48];
    int             night_n;
    time_t          night_t0, night_t1, peak_t;
    float           peak;
    wind_rose_t     rose;            /* station wind over the last 24 h */
} ui_state_t;

/* the 3-hourly strip, plotted as temperature / rain chance / wind (with direction) / humidity:
 * day 0 = now + the next slots, day k = the 3-hour slots of the k-th day from today */
typedef enum { SLOTS_TEMP, SLOTS_RAIN, SLOTS_WIND, SLOTS_HUM } slots_kind_t;
int ui_slots(const ui_state_t *s, slots_kind_t kind, bool icons, int day, chart24_slot_t *out, int max);
time_t ui_day_start(time_t now, int k);           /* local midnight k days from now */
void   ui_local(time_t t, struct tm *out);         /* localtime, portable */
/* sunrise / sunset of local day k (0 = today) from the forecast's sun[]; false = not known */
bool ui_sun_day(const wx_snapshot_t *w, time_t now, int k, time_t *rise, time_t *set);
/* the next sunrise and the next sunset after now (0 = not known) */
void ui_sun_next(const wx_snapshot_t *w, time_t now, time_t *rise, time_t *set);
void ui_day_label(time_t now, int k, char *buf, size_t n);   /* "Today", "Mon": a "?" day card */

/* navigation between the pages */
typedef enum { PAGE_HOME, PAGE_FORECAST, PAGE_OUTSIDE, PAGE_BEDROOM, PAGE_SETTINGS } ui_page_t;
/* tileview column: Settings sits left of Home (a swipe right from Home), the rest follow */
static inline int ui_page_col(ui_page_t p) { return p == PAGE_SETTINGS ? 0 : (int)p + 1; }
void ui_goto(ui_page_t page);
void ui_forecast_select_day(int day);            /* Forecast chart shows that day (0 = next 24 h) */
/* make a card a tap target: subtle press feedback, cb on click (scrolling cancels the click) */
void ui_tap(lv_obj_t *obj, lv_event_cb_t cb, void *user);

/* home */
void ui_home_create(lv_obj_t *tile);
void ui_home_update(const ui_state_t *s);

/* settings (left of Home) */
void ui_settings_create(lv_obj_t *tile);
void ui_settings_update(const ui_state_t *s);
/* Settings sections, in list order; ui_settings_section opens one (a notification's "Open") */
typedef enum { SET_DISPLAY, SET_NIGHT, SET_WIFI, SET_LOC, SET_WEEK, SET_DB, SET_UNITS, SET_SYSTEM, SET_ABOUT, SET_COUNT } ui_set_sect_t;
void ui_settings_section(ui_set_sect_t s);
/* Settings > Database (ui_settings_db.c) */
void ui_db_build(lv_obj_t *page, int32_t pad, int32_t w, int32_t h);
void ui_db_update(const ui_state_t *s);
/* Settings > Database > Keys (ui_settings_keys.c): the sheet to add the token / API key */
void ui_keys_open(lv_obj_t *from);
/* refresh now (pull down on Home, Settings > Database "Check now") */
typedef enum { UI_REFRESH_IDLE, UI_REFRESH_BUSY, UI_REFRESH_OK, UI_REFRESH_FAIL } ui_refresh_t;
void ui_refresh_now(void);
ui_refresh_t ui_refresh_state(void);
/* the device's name: Helia (Helianthus, the sunflower) */
#define UI_DEVICE_NAME "Helia"
/* first-start setup flow (ui_setup.c) */
void ui_setup_create(lv_obj_t *scr);
bool ui_setup_active(void);
void ui_pause_check(void);                       /* a cover came or went: the buddy rests / plays */
void ui_reload(void);                             /* read every source again and redraw the pages */
/* the setup flow borrows a Settings section page (Wi-Fi) and gives it back */
lv_obj_t *ui_settings_borrow(ui_set_sect_t s);
void ui_settings_return(ui_set_sect_t s);
/* Settings > About (ui_settings_about.c) */
/* Settings > Units > Time zone: the city picker; changed() runs after a new zone is applied */
void ui_tz_open(lv_obj_t *from, void (*changed)(void));
void ui_about_build(lv_obj_t *page, int32_t pad, int32_t w, int32_t h);
void ui_about_update(const ui_state_t *s);
/* Settings > Wi-Fi (ui_settings_wifi.c): built into the section page; shown = selected */
void ui_wifi_build(lv_obj_t *page, int32_t pad, int32_t w, int32_t h);
void ui_wifi_shown(void);
void ui_wifi_page_tick(void);                     /* every second: redraw when the link changed */
void ui_kb_style(lv_obj_t *kb);                   /* the on-screen keyboard's look (Wi-Fi, Location) */
/* Settings > Location (ui_settings_loc.c); changed() runs after a place is saved */
void ui_loc_build(lv_obj_t *page, int32_t pad, int32_t w, int32_t h, void (*changed)(void));
void ui_loc_update(void);
void ui_loc_open(lv_obj_t *from, void (*changed)(void));
void ui_night_now(void);                          /* the night clock, now (Settings > Night clock) */
/* the data screens' static navy background (history pages, Settings), rendered once, shared */
lv_draw_buf_t *ui_data_bg(void);
/* Wi-Fi signal: level 1..4 by RSSI (-55 / -67 / -75 dBm); glyph small = 22 px, else 24 */
int ui_wifi_level(int rssi);
const char *ui_wifi_word(int rssi);
const lv_image_dsc_t *ui_wifi_glyph(bool connected, int rssi, bool small);
void ui_wifi_status_update(void);

/* Forecast, Outside, Bedroom */
void ui_forecast_create(lv_obj_t *tile);
void ui_forecast_update(const ui_state_t *s);
void ui_outside_create(lv_obj_t *tile);
void ui_outside_update(const ui_state_t *s);
void ui_bedroom_create(lv_obj_t *tile);
void ui_bedroom_update(const ui_state_t *s);

/* data quality: never reported (sensor not installed) / offline (older than 5 min) / current */
typedef enum { Q_NONE, Q_STALE, Q_LIVE } ui_q_t;
static inline bool ui_live(const ui_state_t *s, metric_id_t m) { return s->q[m] == Q_LIVE; }
/* "Offline since 10:42" (today) / "Offline since 4 Dec", or "No data" when never reported */
void ui_offline_text(const ui_state_t *s, metric_id_t m, char *buf, size_t n);

extern const metric_id_t UI_ROOM_AIR[3];          /* CO2, PM2.5, PM10 */
/* bedroom air status from the confirmed indoor AQI level; level: L_AQI index, -1 = no data */
const char *ui_room_status(const ui_state_t *s, uint32_t *rgb, int *level);

/* outdoor air: the station's own sensor when it reports, else the OWM estimate for the area */
typedef enum { AIR_NONE, AIR_STATION, AIR_OWM } ui_air_src_t;
typedef struct {
    ui_air_src_t src;
    bool         stale;      /* only an old reading (station offline and OWM too) */
    const char  *name;       /* "Moderate" */
    const char  *verdict;    /* "Moderate. Sensitive people take care" */
    uint32_t     rgb;        /* level colour (grey when stale) */
    float        frac;       /* position on UI_RAMP_AIR */
    float        pm25;       /* µg/m³, NAN if unknown */
    int          tier;       /* the same steps from either source: 0 good, 1 fair / moderate, 2 sensitive
                                (EU "Moderate", EPA "USG"), 3 poor / unhealthy, 4 very poor and worse; -1 none */
} ui_air_t;
void ui_out_air(const ui_state_t *s, ui_air_t *a);

/* time formatting helpers */
void ui_fmt_hm(time_t t, char *buf, size_t n);         /* "11:08" / "11:08 AM" (Settings > Units) */
void ui_fmt_clock(time_t t, char *buf, size_t n);      /* the big clocks' digits: "11:08" / "02:30" */
const char *ui_fmt_ampm(time_t t);                      /* "AM" / "PM", "" on a 24-hour clock */
void ui_fmt_hour(int h, char *buf, size_t n);          /* "22:00" / "10 PM" */
/* Settings > Units changed: everything shown again in the new units */
void ui_units_changed(void);
void ui_fmt_date(time_t t, char *buf, size_t n);       /* "Sunday, 6 December" */
