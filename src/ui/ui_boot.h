/*
 * ui_boot.h  -  Boot screen
 */
#pragma once
#include "lvgl.h"

void ui_boot_create(lv_obj_t *scr);
void ui_boot_progress(int pct, const char *what);   /* 0..100; what: "Loading pages" */
void ui_boot_raise(void);                            /* keep it above what the stage just built */
void ui_boot_close(void);
bool ui_boot_shown(void);
