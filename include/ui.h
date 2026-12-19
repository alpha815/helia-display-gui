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

#ifdef __cplusplus
}
#endif
