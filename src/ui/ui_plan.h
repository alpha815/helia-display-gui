/*
 * ui_plan.h  -  "For your day" tips on Home
 */
#pragma once
#include "ui_priv.h"

typedef enum { PLAN_OUT, PLAN_BACK, PLAN_NEXT_OUT, PLAN_OFF, PLAN_NEXT_OFF } plan_mode_t;
typedef enum { PT_RAIN, PT_WEAR, PT_MASK, PT_SUN, PT_LAUNDRY, PT_AIRING, PT_OUTDOOR, PT_SKY, PT_TONIGHT, PT_COUNT } plan_kind_t;

#define PLAN_TIPS 4
typedef struct {
    plan_kind_t kind;
    char        text[24];      /* one line of the tile (≤ 130 px at 21 px semibold) */
    uint32_t    accent;        /* 0 = the kind's own colour; else a level colour (UV, air, rain) */
} plan_tip_t;

typedef struct {
    plan_mode_t mode;
    time_t      day;           /* local midnight of the planned day */
    bool        work;          /* the planned day is a work day (after a swap) */
    char        title[40];
    plan_tip_t  tip[PLAN_TIPS];
} plan_t;

void ui_plan(const ui_state_t *s, plan_t *p);

const lv_image_dsc_t *ui_plan_icon(plan_kind_t k);
const char           *ui_plan_name(plan_kind_t k);
uint32_t              ui_plan_rgb(plan_kind_t k);

/* the day pill: a holiday on a work day, or work on a day off (that date only) */
void ui_plan_swap(time_t day);
