/*
 * ui_theme.h  -  Design tokens and widget builders
 */
#pragma once
#include "lvgl.h"
#include "assets/ui_assets.h"

#ifdef __cplusplus
extern "C" {
#endif

/* colours (0xRRGGBB) */
#define UI_WHITE      0xFFFFFF
#define UI_PILL_TEXT  0x1B2A4A
#define UI_SUN        0xF7C948
#define UI_RAIN       0x9ED2FF
#define UI_GOOD       0x5BE38F
#define UI_WARN       0xFFC145
#define UI_BAD        0xFF7A6B

/* opacities over the sky */
#define UI_OPA_GLASS     41    /* .16 */
#define UI_OPA_GLASS_HI  66    /* .26 */
#define UI_OPA_TILE      31    /* .12 */
#define UI_OPA_PILL      235   /* .92 */
#define UI_OPA_LINE      64    /* .25 */
#define UI_OPA_T2        204   /* .80 secondary text */
#define UI_OPA_T3        153   /* .60 tertiary text */
#define UI_OPA_OFF       115   /* .45 offline (stale) data */
#define UI_RGB_OFF       0x8E99AB   /* offline: neutral grey instead of a level colour */

#define UI_RADIUS     28
#define UI_W          1280
#define UI_H          800

typedef enum { UI_W300, UI_W500, UI_W600, UI_W700 } ui_weight_t;

const lv_font_t *ui_font(ui_weight_t w, int32_t px);
/* a separate instance whose missing glyphs come from `fallback` (keyboard: LV_SYMBOL_* from
 * Montserrat); not cached: create once */
const lv_font_t *ui_font_fallback(ui_weight_t w, int32_t px, const lv_font_t *fallback);

static inline lv_color_t ui_rgb(uint32_t rgb) { return lv_color_hex(rgb); }

/* a bare container: no style, no scroll, no click */
lv_obj_t *ui_box(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h);
/* glass card: white at opa, radius, no padding (callers place children absolutely). A translucent
 * card is tinted glass (ui_glass) */
lv_obj_t *ui_card(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h, lv_opa_t opa, int32_t radius);

/* Tinted glass: a glass card is drawn as an opaque vertical gradient of the colours translucent
 * white would show over the background (avoids per-pixel blending). A root names its background
 * (*bg, RGB565, at the root's origin); call ui_glass_refresh() after the background changes.
 * Boxes under ~50 × 50 and coloured ones stay translucent. */
void ui_glass(lv_obj_t *card, lv_opa_t opa);            /* ui_card does it for a translucent card */
void ui_glass_set_opa(lv_obj_t *card, lv_opa_t opa);    /* instead of bg_opa on a glass card */
void ui_glass_pressed(lv_obj_t *card, lv_opa_t opa);    /* the press look (ui_tap) */
void ui_glass_root(lv_obj_t *root, lv_draw_buf_t *const *bg);
void ui_glass_refresh(void);
/* mark an opaque full-size image as covering its area so LVGL skips what is under it
 * (lv_image never reports cover on its own) */
void ui_cover(lv_obj_t *img);
/* label in weight/px, colour and text opacity */
lv_obj_t *ui_label(lv_obj_t *parent, const char *text, ui_weight_t w, int32_t px, uint32_t rgb, lv_opa_t opa);
/* image tinted to rgb (line icons are white; weather icons pass opa 0 to keep their colours) */
lv_obj_t *ui_icon(lv_obj_t *parent, const lv_image_dsc_t *img, uint32_t rgb, lv_opa_t recolor_opa);
/* flex row / column container sized to content */
lv_obj_t *ui_row(lv_obj_t *parent, int32_t gap, lv_flex_align_t cross);
lv_obj_t *ui_col(lv_obj_t *parent, int32_t gap, lv_flex_align_t cross);
/* let children draw up to px outside obj (LVGL 9.6 clips overflow to the ext-draw area) */
void ui_overflow(lv_obj_t *obj, int32_t px);
/* the small "card label": optional icon + 18/500 text at t2 */
lv_obj_t *ui_card_label(lv_obj_t *parent, const lv_image_dsc_t *icon, const char *text);

#ifdef __cplusplus
}
#endif
