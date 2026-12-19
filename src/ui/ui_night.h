/*
 * ui_night.h  -  Night clock overlay
 */
#pragma once
#include "lvgl.h"
#include "ui_priv.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { NIGHT_AMBER, NIGHT_RED } night_tone_t;

void ui_night_create(lv_obj_t *scr, void (*on_wake)(void));
void ui_night_show(night_tone_t tone);           /* fades in over everything */
void ui_night_hide(void);
bool ui_night_shown(void);
void ui_night_update(const ui_state_t *s);       /* the readings (each data refresh) */
void ui_night_tick(time_t now);                  /* the time; call every second, cheap */
void ui_night_tick_force(void);                  /* the time again now (12 / 24 h changed) */

#ifdef __cplusplus
}
#endif
