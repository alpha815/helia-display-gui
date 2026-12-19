/*
 * ui_comp.h  -  Shared page components
 */
#pragma once
#include "lvgl.h"
#include "ui_theme.h"
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* top bar: optional home button + date on the left, page pill centred. Returns the left row */
lv_obj_t *ui_topbar(lv_obj_t *tile, const lv_image_dsc_t *icon, const char *page, bool home_btn);
/* the date in every top bar ("Sunday, 6 December") */
void      ui_topbar_date(time_t now);
/* Home's page pill: hidden when idle, shown on touch */
void      ui_topbar_home_pill_show(bool show);
lv_obj_t *ui_topbar_home_pill(void);         /* its row, NULL before the topbars exist */
lv_obj_t *ui_topbar_row(int i);              /* the header rows (left groups, pills), NULL past the last */

/* metric tile 292×328: icon + title, verdict (23/600) below */
lv_obj_t *ui_tile(lv_obj_t *parent, int32_t x, int32_t y, const lv_image_dsc_t *icon, const char *title, lv_obj_t **verdict);
/* big value at the tile's bottom-left: 52/500 + unit 22/500 (baselines aligned) */
void      ui_bigval(lv_obj_t *tile, lv_obj_t **value, lv_obj_t **unit);
/* a big value that may be a word ("Very unhealthy"): sets the text at 52 px, or 44 / 34 when it
 * would not fit max_w, on the same baseline */
void      ui_bigval_fit(lv_obj_t *value, const char *text, int32_t max_w);
/* the advance width of a line of text (no wrap, no letter space) */
int32_t   ui_text_w(const char *s, const lv_font_t *f);
/* caption 16/500 t2 at left 24, its box bottom at `bottom` px above the tile bottom */
lv_obj_t *ui_cap(lv_obj_t *tile, const char *text, int32_t bottom);
/* centred value + caption over a gauge / compass box */
void      ui_center_value(lv_obj_t *parent, int32_t y, int32_t h, int32_t px, lv_obj_t **value, lv_obj_t **cap);
/* a row of captions spread over w: "Low 9°" ... "High 21°" */
lv_obj_t *ui_caps_row(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, const char *const *texts, int n, lv_obj_t **labels);

/* offline data (older than 5 min): faded, level colours turn grey. ui_tile_offline keeps the
 * title and verdict (amber, for "Offline since 10:42") undimmed. */
void      ui_dim(lv_obj_t *obj, bool off);
void      ui_tile_offline(lv_obj_t *tile, bool off);
/* never had a reading: a "?" in the tile's top-right corner */
void      ui_tile_nodata(lv_obj_t *tile, bool none);

/* soft track bar (12 px track; the object is 22 px tall so the dot fits, track at y 5) */
lv_obj_t *ui_softbar(lv_obj_t *parent, int32_t x, int32_t y, int32_t w);
void      ui_softbar_set(lv_obj_t *bar, float frac, bool dot, float band0, float band1);   /* band < 0: none */

/* gradient scale with a ring marker (26 px tall) */
extern const uint32_t UI_RAMP_AIR[6], UI_RAMP_SUN[5];
lv_obj_t *ui_scalebar(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, const uint32_t *ramp, int n);
void      ui_scalebar_set(lv_obj_t *bar, float frac, uint32_t ring_fill, const char *text);

/* 270° arc gauge, optional fine ticks and knob */
lv_obj_t *ui_gauge(lv_obj_t *parent, int32_t x, int32_t y, int32_t size, int32_t sw, bool ticks, bool knob);
void      ui_gauge_set(lv_obj_t *g, float frac, uint32_t rgb);

/* compass ring with an arrow at the direction the wind comes from */
lv_obj_t *ui_compass(lv_obj_t *parent, int32_t x, int32_t y, int32_t size);
void      ui_compass_set(lv_obj_t *c, float from_deg);
/* wind rose inside the ring: band[16][4] = share of time per sector (N first, clockwise)
 * and speed band (wind_rose_t.band), stacked outward; NULL = none */
void      ui_compass_set_rose(lv_obj_t *c, const float *band16x4);
/* speed band colours (one hue, dim -> bright with speed), shared by both wind roses */
extern const uint32_t UI_WIND_BAND_RGB[4];

/* sun arc over the day: progress 0..1 */
lv_obj_t *ui_sunarc(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h);
void      ui_sunarc_set(lv_obj_t *a, float frac);   /* frac < 0: no sun on it (another day) */

/* moon phase disc: illum 0..100 %, waning = lit on the left */
lv_obj_t *ui_moon(lv_obj_t *parent, int32_t x, int32_t y, int32_t size);
void      ui_moon_set(lv_obj_t *m, float illum, bool waning);

/* fill under polyline p[0..n) (x ascending, layer coords): c at opa_top (0..1) at y_top,
 * fading to 0 at y_bot. Two draw tasks per segment. */
void      ui_ramp_fill(lv_layer_t *layer, const lv_point_t *p, int n, int32_t y_top, int32_t y_bot, lv_color_t c, float opa_top);

/* sparkline with soft fill, dashed threshold and the peak marked */
lv_obj_t *ui_spark(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h);
void      ui_spark_set(lv_obj_t *s, const float *v, int n, float min, float max, float threshold, const char *th_label);

/* level bar: track white .22, fill frac in rgb (Particles tile) */
lv_obj_t *ui_levelbar(lv_obj_t *parent, int32_t w, int32_t h);
void      ui_levelbar_set(lv_obj_t *bar, float frac, uint32_t rgb);

#ifdef __cplusplus
}
#endif
