/*
 * ui_sky.h  -  Procedural sky backgrounds
 */
#pragma once
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SKY_CLEAR_DAY, SKY_PARTLY_DAY, SKY_CLOUDY_DAY, SKY_RAIN_DAY, SKY_STORM_DAY,
    SKY_FOG_DAY, SKY_HAZE_DAY, SKY_SNOW_DAY, SKY_DAWN, SKY_DUSK,
    SKY_CLEAR_NIGHT, SKY_PARTLY_NIGHT, SKY_CLOUDY_NIGHT, SKY_RAIN_NIGHT,
    SKY_DATA,           /* static background of data screens (metric detail) */
    SKY_COUNT
} sky_theme_t;

const char  *sky_name(sky_theme_t t);            /* "partly-day" */
sky_theme_t  sky_from_name(const char *name);    /* SKY_COUNT if unknown */

/* Render a theme into buf (RGB565, w×h of the buffer). Slow (~100 ms): only on theme change. */
void sky_render(sky_theme_t t, lv_draw_buf_t *buf);

/* Unit cloud (width 100, base y 0, top y -52) sampled at (u, v), s px per unit: returns
 * coverage 0..1, *shade 0 (lit top) .. 1 (underside). variant < SKY_CLOUD_VARIANTS. */
#define SKY_CLOUD_VARIANTS 3
float sky_cloud(int variant, float u, float v, float s, float *shade);

#ifdef __cplusplus
}
#endif
