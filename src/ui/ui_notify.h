/*
 * ui_notify.h  -  Status-bar notifications
 */
#pragma once
#include "lvgl.h"
#include "ui_priv.h"

#define UI_NOTE_OPEN_MS 60000

/* also the order on screen, right to left from the clock: the most important nearest */
typedef enum { NOTE_AIR, NOTE_DB, NOTE_STATION, NOTE_BEDROOM, NOTE_OUTAIR, NOTE_OWM, NOTE_COUNT } note_id_t;

void ui_notify_init(lv_obj_t *status_row);
/* on: set / update the text; a newly fired note opens. off: removed. page PAGE_HOME = no button */
void ui_notify_set(note_id_t id, bool on, const lv_image_dsc_t *icon, uint32_t rgb,
                   const char *title, const char *detail, ui_page_t page);
