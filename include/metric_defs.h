/*
 * metric_defs.h  -  Per-metric units, decimals, colours and levels
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "climate_model.h"

#ifdef __cplusplus
extern "C" {
#endif

#define METRIC_RGB_NODATA 0x5A6782u

/* colour by: health level (MK_LEVEL), comfort of the heat index (MK_COMFORT), own hue (MK_OWN) */
typedef enum { MK_LEVEL, MK_COMFORT, MK_OWN } metric_kind_t;

/* where a metric comes from (named in offline warnings) */
typedef enum { SRC_BEDROOM, SRC_STATION, SRC_OUT_AIR, SRC_COUNT } metric_src_t;

typedef struct {
    float       from;      /* level applies to values >= from */
    const char *name;      /* "Stuffy" */
    uint32_t    rgb;       /* 0xRRGGBB */
    const char *advice;    /* "Open a window" */
} metric_level_t;

typedef struct {
    const char *group;     /* "Bedroom" / "Outside" */
    const char *name;      /* short: "CO₂" */
    const char *title;     /* long: "Carbon dioxide" */
    const char *unit;      /* "ppm", "°C" */
    uint8_t     decimals;
    metric_kind_t kind;
    uint32_t    hue;       /* the metric's own colour (header, icon, legend; the line for MK_OWN) */
    const metric_level_t *levels;   /* MK_LEVEL only */
    uint8_t     n_levels;
    metric_id_t comfort_from;       /* MK_COMFORT: the heat-index metric to classify */
    bool        agg_sum;   /* rain: total instead of average */
    metric_src_t src;
} metric_def_t;

const metric_def_t   *metric_def(metric_id_t id);
const metric_level_t *metric_level(metric_id_t id, float v);   /* MK_LEVEL: level of the value, else NULL */
const metric_level_t *comfort_level(float heat_index_c);        /* comfort scale on the heat index */
const metric_level_t *comfort_levels(uint8_t *n);               /* the whole comfort scale */
/* display units (units.h): values stay in their base unit (def->unit); these convert for display */
void        metric_fmt(metric_id_t id, float v, char *buf, size_t n);   /* "--" if invalid */
float       metric_conv(metric_id_t id, float v);                       /* base -> shown */
float       metric_conv_delta(metric_id_t id, float dv);                /* a difference */
const char *metric_unit(metric_id_t id);                                /* shown unit */
uint8_t     metric_decimals(metric_id_t id);                            /* shown decimals */
bool        metric_converted(metric_id_t id);                           /* shown unit != base */
const char *wind_dir_name(float deg);                           /* "NNE" ... */
const char *beaufort_name(float kmh);                           /* "Light breeze" */
const char *metric_src_name(metric_src_t s);                    /* "Weather station" */

#ifdef __cplusplus
}
#endif
