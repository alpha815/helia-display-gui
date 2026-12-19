/*
 * weather_model.h  -  Data contract between the GUI and the weather forecast
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Open-Meteo (CC BY 4.0) forecast + area air for the place in Settings > Location. cond_id: WMO weather_code
 * as OWM ids: 0 > 800, 1 > 801, 2 > 802, 3 > 804, 45/48 > 741, 51-57 > 300, 61/80 > 500,
 * 63/81 > 501, 65/82 > 502, 66/67 > 511, 71/77/85 > 600, 73 > 601, 75/86 > 602, 95 > 211, 96/99 > 202.
 * air.aqi: European AQI bands 0-20-40-60-80-100+ > 1..5 */
#define WX_SLOTS_MAX 144   /* hourly, 6 days */
#define WX_SUN_DAYS 6     /* today and the next five days (the forecast's days) */
/* no successful refresh for 30 min = offline (the forecast stays on screen) */
#define WX_STALE_S 1800

typedef struct {
    time_t   dt;          /* slot start (forecast) or observation time (current) */
    float    temp;        /* °C */
    float    feels;       /* °C, apparent temperature */
    float    pressure;    /* hPa, sea level */
    uint16_t cond_id;     /* OWM condition id (2xx storm, 3xx/5xx rain, 6xx snow, 7xx atmosphere, 800 clear, 80x clouds) */
    uint8_t  pop;         /* probability of precipitation, 0..100 % (forecast only) */
    float    rain_mm;     /* rain in the slot's hour, or the last hour (current) */
    float    wind_kmh;
    uint16_t wind_deg;    /* direction the wind comes FROM, 0 = north, clockwise */
    uint8_t  hum;         /* % */
    bool     day;         /* daytime */
    float    uv;          /* UV index (WHO scale, 0 at night), NAN = the provider has none */
    uint8_t  aqi;         /* area air for the hour, 1..5 like air.aqi; 0 = none (forecast slots only) */
    float    pm25;        /* µg/m³ for the hour, NAN = none */
} wx_slot_t;

typedef struct {
    bool      ok;
    time_t    updated;            /* when the source last refreshed (0 = never) */
    char      place[48];          /* the place's name (Settings > Location), "" = coordinates */
    int32_t   utc_offset_s;       /* the place's UTC offset */
    time_t    sunrise, sunset;    /* today (= sun[0]) */
    uint8_t   n_sun;              /* valid sun[] entries */
    struct { time_t rise, set; } sun[WX_SUN_DAYS];   /* per local day from today; 0 = none */
    wx_slot_t now;                /* current conditions */
    char      cond_text[32];      /* "Partly cloudy" */
    uint8_t   n;                  /* valid forecast slots */
    wx_slot_t slot[WX_SLOTS_MAX]; /* hourly steps */
    struct { bool ok; uint8_t aqi; float pm25; } air;   /* area air now: aqi 1..5 (Good..Very poor) */
} wx_snapshot_t;

esp_err_t weather_get(wx_snapshot_t *out);   /* copy of the latest data */

/* Source status for Settings > Database (Open-Meteo needs no key) */
typedef struct {
    char     provider[24];        /* "Open-Meteo" */
    char     host[48];            /* "api.open-meteo.com" */
    bool     place_set;           /* a location is chosen (else nothing is fetched) */
    uint16_t poll_s;              /* 600 */
    time_t   last_ok;             /* last successful refresh, 0 = never */
    char     last_error[64];      /* "" = none */
} wx_status_t;
void weather_get_status(wx_status_t *out);

#ifdef __cplusplus
}
#endif
