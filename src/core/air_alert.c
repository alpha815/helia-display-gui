/*
 * air_alert.c  -  Air-quality alert levels
 */
#include "air_alert.h"
#include "metric_defs.h"
#include <math.h>

float alert_margin(metric_id_t m)
{
    switch (m) {
    case M_IN_CO2:                       return 50;     /* ppm */
    case M_IN_PM10: case M_OUT_PM10:     return 5;      /* µg/m³ */
    case M_IN_AQI:  case M_OUT_AQI:      return 5;
    default:                             return 3;      /* PM1 / PM2.5 / PM4 µg/m³ (in and out) */
    }
}

static int level_of(metric_id_t m, float v)
{
    const metric_level_t *l = metric_level(m, v);
    return l ? (int)(l - metric_def(m)->levels) : -1;
}

void alert_reset(alert_state_t *a)
{
    a->level = a->pending = -1;
    a->since = 0;
}

int alert_feed(alert_state_t *a, metric_id_t m, float v, bool fresh, time_t now)
{
    if (!fresh || !isfinite(v)) { alert_reset(a); return -1; }
    const int up = level_of(m, v);                       /* where the value is */
    if (a->level < 0) {                                  /* first fresh reading: take it as it is */
        a->level = a->pending = (int8_t)up;
        a->since = now;
        return a->level;
    }
    /* lower only if the value is clearly below: the level it would have with the margin added */
    const int down = level_of(m, v + alert_margin(m));
    int target = up > a->level ? up : down < a->level ? down : a->level;

    if (target != a->pending) {
        /* stepping back towards the confirmed level but still past it: keep the clock */
        bool keep = (a->pending > a->level && target > a->level && target < a->pending)
                 || (a->pending < a->level && target < a->level && target > a->pending);
        a->pending = (int8_t)target;
        if (!keep) a->since = now;
    }
    if (a->pending != a->level) {
        uint32_t hold = a->pending > a->level ? ALERT_HOLD_UP_S : ALERT_HOLD_DOWN_S;
        if (now - a->since >= (time_t)hold) a->level = a->pending;
    }
    return a->level;
}

uint32_t alert_pending_s(const alert_state_t *a, time_t now)
{
    if (a->level < 0 || a->pending == a->level) return 0;
    uint32_t hold = a->pending > a->level ? ALERT_HOLD_UP_S : ALERT_HOLD_DOWN_S;
    time_t left = (time_t)hold - (now - a->since);
    return left > 0 ? (uint32_t)left : 0;
}
