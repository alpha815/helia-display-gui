/*
 * climate_model.h  -  Data contract between the GUI and the sensor database
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* every value, derived ones included (AQI, heat index, dew point, gust), comes computed from
 * the data source; the GUI only classifies and displays */
typedef enum {
    /* indoor node (bedroom): SPS30 + CO2 + T/H */
    M_IN_AQI, M_IN_CO2, M_IN_PM25, M_IN_PM10, M_IN_TEMP, M_IN_HUM,
    /* own weather station */
    M_OUT_TEMP, M_OUT_HUM, M_OUT_PRESS, M_OUT_WIND, M_OUT_WDIR, M_OUT_RAIN, M_OUT_LUX,
    /* more indoor PM sizes and derived values */
    M_IN_PM1, M_IN_PM4,
    M_IN_HEAT,      /* indoor heat index, °C */
    M_OUT_HEAT,     /* outdoor heat index ("feels like" from the station), °C */
    M_OUT_DEW,      /* dew point, °C */
    M_OUT_GUST,     /* max wind over the last 10 min, km/h */
    /* outdoor air node: until it reports, the GUI uses the forecast's area air instead */
    M_OUT_PM25, M_OUT_PM10,
    M_OUT_AQI,      /* outdoor AQI from PM2.5, computed in the database like M_IN_AQI */
    M_OUT_PM1,      /* outdoor air node PM1.0 */
    M_COUNT
} metric_id_t;

typedef enum { RANGE_1H, RANGE_6H, RANGE_24H, RANGE_7D, RANGE_30D, RANGE_COUNT } range_t;

/* span / aggregation window per range -> 60, 72, 96, 168, 30 points.
 * RANGE_30D is one point per day with min / max / mean. */
static inline uint32_t range_span_s(range_t r) {
    static const uint32_t v[] = {3600, 21600, 86400, 604800, 2592000};
    return v[r];
}
static inline uint32_t range_step_s(range_t r) {
    static const uint32_t v[] = {60, 300, 900, 3600, 86400};
    return v[r];
}

/* last value of every metric with its sample time (thread-safe copy); live_fresh() decides
 * whether it is still current */
#define LIVE_STALE_S 300  /* older than 5 min = offline */
typedef struct {
    float  v[M_COUNT];
    bool   ok[M_COUNT];   /* a value exists (it may be old) */
    time_t t[M_COUNT];    /* sample time of v[i]; 0 = never reported (sensor not installed) */
    time_t updated;       /* last successful read from the database, 0 = never */
} live_snapshot_t;

static inline bool live_fresh(const live_snapshot_t *l, metric_id_t m, time_t now) {
    return l->ok[m] && l->t[m] != 0 && now - l->t[m] <= LIVE_STALE_S;
}

/* Small per-metric facts for verdicts ("1° warmer than yesterday", "Currently rising"). */
typedef struct {
    bool  ok;
    float today_min, today_max;   /* since local midnight */
    float ago_24h;                /* value 24 h ago (NAN if unknown) */
    float ago_3h;                 /* value 3 h ago (pressure trend) */
    float today_sum;              /* rain: total since midnight */
} metric_stats_t;

/* History for one metric. Arrays are heap/PSRAM allocated, NAN = gap.
 * y_min / y_max are set only for RANGE_30D (daily low / high), else NULL. */
typedef struct {
    metric_id_t metric;
    range_t     range;
    uint8_t     periods_back;     /* 0 = current period, 1 = previous (comparison line) */
    uint16_t    n;
    float      *y;                /* mean (sum for rain) per window */
    float      *y_min, *y_max;
    time_t      t0;               /* end time of window y[0] (windows aligned to the clock) */
    uint32_t    step_s;           /* seconds between points */
    bool        last_is_live;     /* y[n-1] is the live value at "now", not a full window */
} series_t;

/* M_OUT_WDIR series hold circular means per window; y_min / y_max equal y */
/* called once per query that returned ESP_OK, from any task (no LVGL lock needed); the callee
 * owns s, NULL on error */
typedef void (*series_cb_t)(series_t *s, esp_err_t err, void *user);

/* poll every source now (pull down on Home); cb runs once from the data-layer task with ESP_OK
 * or the first error. ESP_ERR_INVALID_STATE if a refresh is already running (no cb) */
typedef void (*refresh_cb_t)(esp_err_t err, void *user);
esp_err_t climate_refresh(refresh_cb_t cb, void *user);

esp_err_t climate_get_live(live_snapshot_t *out);
esp_err_t climate_get_stats(metric_id_t m, metric_stats_t *out);
esp_err_t climate_query_series(metric_id_t m, range_t r, uint8_t periods_back, series_cb_t cb, void *user);
void      series_free(series_t *s);   /* NULL-safe */

/* wind rose: share of samples per sector over a range, split by speed band (synchronous) */
#define WIND_SECTORS 16                 /* N, NNE, NE, ... (sector i centred on i * 22.5°) */
#define WIND_BANDS   4                  /* km/h: < 6 light air, 6-20 breeze, 20-39 fresh, >= 39 strong */
#define WIND_CALM_KMH 1.0f              /* below this a sample counts as calm, with no direction */
static inline float wind_band_from(int b) {
    static const float v[WIND_BANDS] = {WIND_CALM_KMH, 6, 20, 39};
    return v[b];
}
typedef struct {
    bool     ok;
    range_t  range;
    uint32_t samples;                   /* all samples, calm included */
    float    calm;                      /* share of calm samples, 0..1 */
    float    freq[WIND_SECTORS];        /* share of all samples per sector (sum + calm = 1) */
    float    band[WIND_SECTORS][WIND_BANDS];   /* the same split by speed band (sums to freq) */
    float    mean_kmh[WIND_SECTORS];    /* mean speed per sector, NAN when empty */
    uint8_t  prevailing;                /* sector with the highest freq */
} wind_rose_t;
esp_err_t climate_get_wind_rose(range_t r, wind_rose_t *out);

/* Settings > Database status; the token never leaves the data layer */
typedef struct {
    char     url[96], org[48], bucket[48];
    uint16_t poll_s;
    bool     connected;
    uint32_t latency_ms;
    time_t   last_ok;                 /* 0 = never */
    uint32_t q_ok, q_fail;
    char     last_error[96];
} db_status_t;

void climate_get_db_status(db_status_t *out);

#ifdef __cplusplus
}
#endif
