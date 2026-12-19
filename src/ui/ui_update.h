/*
 * ui_update.h  -  System screen (update, restart, reset)
 */
#pragma once
#include "lvgl.h"
#include <stdbool.h>

void ui_update_create(lv_obj_t *scr);
bool ui_update_shown(void);
/* a busy screen with a spinner (no progress, no versions); stays until the device restarts */
void ui_update_busy(const char *title, const char *text);
