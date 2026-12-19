/*
 * ui_chart24.h  -  24-hour forecast chart
 */
#pragma once
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CHART24_MAX 25    /* points: now + 24 hours */
#define CHART24_COLS 9    /* major points (labelled columns) */

typedef struct {
    bool    major;       /* labelled: a column of its own; else a point on the curve (and a bar) only */
    float   x;           /* position in columns: majors 0, 1, 2 ...; minors in between */
    char    t[8];        /* "Now", "12:00" (majors) */
    float   v;           /* plotted value */
    char    label[10];   /* "17°", "8 km/h" */
    uint8_t pop;         /* rain chance % (bars) */
    int8_t  icon;        /* ui_wx_icon_t, -1 = none */
    int16_t dir;         /* wind from (degrees, 0 = N): drawn as an arrow instead of the dot; -1 = none */
} chart24_slot_t;

typedef struct {
    int32_t top, bottom_gap;          /* curve between top and h - bottom_gap */
    int32_t line_w, dot_r;
    float   fill_opa;                 /* fill gradient start opacity */
    int32_t val_px, val_dy;           /* value label size, baseline above the dot */
    int32_t pop_px, pop_dy;           /* pop label size, baseline below the bottom line */
    int32_t time_px, time_dy;         /* time label size, baseline above the chart bottom */
    int32_t bar_w, bar_r;
    float   bar_k;                    /* bar height px per % */
    lv_opa_t bar_opa;
    bool    col_lines;                /* faint separators from y 70 */
    int32_t icon_px;                  /* 0 = no icons; else icon row at the top */
} chart24_style_t;

extern const chart24_style_t CHART24_HOME, CHART24_FORECAST;

lv_obj_t *ui_chart24_create(lv_obj_t *parent, int32_t w, int32_t h, const chart24_style_t *style);
void      ui_chart24_set(lv_obj_t *chart, const chart24_slot_t *slots, int n);

#ifdef __cplusplus
}
#endif
