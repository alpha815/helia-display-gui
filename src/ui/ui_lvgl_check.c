/*
 * ui_lvgl_check.c  -  LVGL configuration checks
 */
#include "lvgl.h"

#if LVGL_VERSION_MAJOR != 9 || LVGL_VERSION_MINOR < 6
#error "helia-gui needs LVGL 9.6 or a later 9.x"
#endif

/* the Figtree fonts are TrueType subsets rendered at run time (ui_theme.c) */
#if !LV_USE_TINY_TTF
#error "lv_conf.h: LV_USE_TINY_TTF must be 1 (the GUI's fonts)"
#endif
#if !LV_FONT_MONTSERRAT_24
#error "lv_conf.h: LV_FONT_MONTSERRAT_24 must be 1 (the keyboard's key symbols)"
#endif

/* the level scales (air: 6 colours) are one gradient */
#if LV_GRADIENT_MAX_STOPS < 6
#error "lv_conf.h: LV_GRADIENT_MAX_STOPS must be at least 6"
#endif
/* rounded cards, arcs, shadows */
#if !LV_DRAW_SW_COMPLEX
#error "lv_conf.h: LV_DRAW_SW_COMPLEX must be 1"
#endif

/* widgets */
#if !LV_USE_LABEL || !LV_USE_IMAGE || !LV_USE_BAR || !LV_USE_SLIDER || !LV_USE_SWITCH || \
    !LV_USE_SPINNER || !LV_USE_SPAN || !LV_USE_TEXTAREA || !LV_USE_KEYBOARD || !LV_USE_TILEVIEW || !LV_USE_CANVAS
#error "lv_conf.h: the GUI needs LV_USE_LABEL, IMAGE, BAR, SLIDER, SWITCH, SPINNER, SPAN, TEXTAREA, KEYBOARD, TILEVIEW and CANVAS (the buddy's head)"
#endif
/* the phone page for the keys (Settings > Database > Keys, setup) */
#if !LV_USE_QRCODE
#error "lv_conf.h: LV_USE_QRCODE must be 1"
#endif

typedef int ui_lvgl_check_t;   /* not an empty translation unit */
