/*
 * ui_series.h  -  History queries on the LVGL thread
 */
#pragma once
#include "climate_model.h"

/* done() runs once on the LVGL thread, owns s (series_free); s == NULL on error */
typedef void (*ui_series_done_t)(series_t *s, esp_err_t err, void *user);

void ui_series_query(metric_id_t m, range_t r, uint8_t periods_back, ui_series_done_t done, void *user);
