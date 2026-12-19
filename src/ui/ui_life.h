/*
 * ui_life.h  -  Weather buddy and card animation
 */
#pragma once
#include "lvgl.h"
#include "ui_wx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* card: the Current-weather card (816×300); icon: its weather icon (bobs) */
void ui_life_create(lv_obj_t *card, lv_obj_t *icon);
/* mood + theme pick the act; wind drives the clouds; sun_frac leans the head */
void ui_life_set(ui_mood_t mood, sky_theme_t theme, float wind_kmh, float wdir_deg, float sun_frac);
/* indoor air tier: 0 fine/offline, 1 sensitive, 2 unhealthy+; rgb = AQI level colour. Overrides the weather act */
void ui_life_set_air(int tier, uint32_t rgb);
/* accessories over any act (mask: poor outdoor air, shades: very high UV); not during the air act */
void ui_life_set_wear(bool mask, bool shades);
void ui_life_pause(bool pause);
/* move the 360×300 stage to host at x,y (first-boot Welcome); host NULL returns it to Home */
void ui_life_visit(lv_obj_t *host, int32_t x, int32_t y);

#ifdef __cplusplus
}
#endif
