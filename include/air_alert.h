/*
 * air_alert.h  -  Air-quality alert levels with hold time and hysteresis
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "climate_model.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ALERT_HOLD_UP_S   300     /* 5 min above a threshold before the level rises */
#define ALERT_HOLD_DOWN_S 600     /* 10 min clearly below before it falls back */

/* tiers on the metric_defs level index (CO2: 2 = Stuffy >= 1200, 3 = Poor >= 1600;
 * PM2.5: 2 = Sensitive >= 35.5, 3 = Unhealthy >= 55.5) */
#define ALERT_WARN  2
#define ALERT_ALARM 3

typedef struct {
    int8_t level;      /* confirmed level, -1 = unknown (no fresh reading) */
    int8_t pending;    /* the level the value points to right now */
    time_t since;      /* when the value started pointing at `pending` */
} alert_state_t;

void  alert_reset(alert_state_t *a);
/* feed the latest reading; returns the confirmed level (-1 when not fresh). A rise must hold
 * ALERT_HOLD_UP_S, a fall ALERT_HOLD_DOWN_S below threshold - margin; the first fresh reading
 * is taken as it is */
int   alert_feed(alert_state_t *a, metric_id_t m, float v, bool fresh, time_t now);
/* the margin a value must drop below a threshold before it counts as lower */
float alert_margin(metric_id_t m);
/* seconds until a pending change is confirmed, 0 = nothing pending */
uint32_t alert_pending_s(const alert_state_t *a, time_t now);

#ifdef __cplusplus
}
#endif
