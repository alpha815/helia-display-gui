/*
 * ui_detail.h  -  Metric detail page
 */
#pragma once
#include "lvgl.h"
#include "ui_priv.h"

void ui_detail_create(lv_obj_t *scr);
/* back = page to return to; false if the metric never reported */
bool ui_detail_open(metric_id_t m, ui_page_t back);
void ui_detail_close(void);
bool ui_detail_is_open(void);
lv_obj_t *ui_detail_root(void);                  /* the page's full-screen root (ui.c: not a cover) */
void ui_detail_update(const ui_state_t *s);      /* every data refresh */
void ui_detail_debug(void);                      /* UI_DETAIL / UI_RANGE / UI_AT */
int  ui_detail_bench_cursor(int k);              /* UI_BENCH: the cursor to the k-th of 40 spots; the point count */

/* ui.c: the page shows / hides (page dots, the buddy's animation) */
void ui_detail_shown(bool shown);
