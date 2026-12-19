/*
 * ui.h  -  GUI entry point
 */
#pragma once
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* call once with the LVGL lock held. Sim: UI_SNAPSHOT=<file.png> renders the first frame
 * and exits; UI_PAGE=<0..3> picks the start page */
void ui_init(void);

/* Back to Home after `ms` without a touch, from any page or a history; 0: never (default 60 s).
 * It waits while something covers the screen: a sheet, the night clock, an update, the setup. */
void ui_set_home_timeout(uint32_t ms);

#ifdef __cplusplus
}
#endif
