/*
 * test_air_alert.c  -  Alert level unit tests
 */
#include "air_alert.h"
#include <stdio.h>

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* feed v every 30 s for `secs` seconds; returns the last level */
static int run(alert_state_t *a, metric_id_t m, float v, time_t *t, int secs)
{
    int l = -1;
    for (int s = 0; s < secs; s += 30, *t += 30) l = alert_feed(a, m, v, true, *t);
    return l;
}

int main(void)
{
    alert_state_t a;
    time_t t = 1000000;

    /* boot: taken as it is */
    alert_reset(&a);
    CHECK(alert_feed(&a, M_IN_CO2, 650, true, t) == 0, "seed fresh");
    alert_reset(&a);
    CHECK(alert_feed(&a, M_IN_CO2, 1700, true, t) == 3, "seed bad room shows at once");

    /* a 3-minute spike does not fire */
    alert_reset(&a);
    alert_feed(&a, M_IN_CO2, 650, true, t);
    CHECK(run(&a, M_IN_CO2, 1300, &t, 180) == 0, "spike of 3 min stays Excellent");
    CHECK(run(&a, M_IN_CO2, 650, &t, 60) == 0, "back down");

    /* 5 min above 1200 fires Stuffy (level 2) */
    CHECK(run(&a, M_IN_CO2, 1300, &t, 270) == 0, "4.5 min: still pending");
    CHECK(alert_pending_s(&a, t) > 0, "pending seconds reported");
    CHECK(run(&a, M_IN_CO2, 1300, &t, 60) == 2, "5 min: Stuffy");

    /* hovering just under the line (inside the 50 ppm margin) does not clear */
    CHECK(run(&a, M_IN_CO2, 1170, &t, 1200) == 2, "1170 for 20 min stays Stuffy (margin)");
    /* clearly below for 10 min clears to Good (level 1: 800..1200) */
    CHECK(run(&a, M_IN_CO2, 1100, &t, 540) == 2, "9 min below: still Stuffy");
    CHECK(run(&a, M_IN_CO2, 1100, &t, 90) == 1, "10 min below: Good");

    /* jump two levels then settle one: the hold is not restarted */
    alert_reset(&a);
    alert_feed(&a, M_IN_CO2, 650, true, t);
    run(&a, M_IN_CO2, 1700, &t, 120);                    /* Poor for 2 min */
    CHECK(run(&a, M_IN_CO2, 1400, &t, 210) == 2, "above 1200 for 5 min in total: Stuffy");

    /* offline resets, coming back takes the value as it is */
    CHECK(alert_feed(&a, M_IN_CO2, 1400, false, t) == -1, "offline: unknown");
    CHECK(alert_feed(&a, M_IN_CO2, 700, true, t + 30) == 0, "back online: as it is");

    /* PM2.5: 55.5 Unhealthy needs 5 min, margin 3 */
    alert_reset(&a);
    alert_feed(&a, M_IN_PM25, 8, true, t);
    CHECK(run(&a, M_IN_PM25, 60, &t, 330) == 3, "PM2.5 60 for 5 min: Unhealthy");
    CHECK(run(&a, M_IN_PM25, 54, &t, 900) == 3, "54 (inside margin) keeps Unhealthy");
    CHECK(run(&a, M_IN_PM25, 40, &t, 630) == 2, "40 for 10 min: Sensitive");

    printf(fails ? "%d FAILED\n" : "all alert tests passed\n", fails);
    return fails != 0;
}
