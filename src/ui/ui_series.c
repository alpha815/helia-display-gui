/*
 * ui_series.c  -  History queries on the LVGL thread
 */
#include "ui_series.h"
#include "lvgl.h"
#include <stdint.h>

/* lock-free slots: each state (FREE -> WAIT -> READY -> FREE) has exactly one writer */
#if defined(_MSC_VER)
#include <intrin.h>
#define LOAD_ACQ(p)      (*(volatile long *)(p))                 /* x86 volatile: acquire/release */
#define STORE_REL(p, v)  _InterlockedExchange((volatile long *)(p), (long)(v))
#else
#define LOAD_ACQ(p)      __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define STORE_REL(p, v)  __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#endif

#define SLOTS   16       /* in flight at once: the detail page asks for up to 4, Home for 1 */
#define POLL_MS 15

enum { FREE, WAIT, READY };

static struct {
    long             state;      /* FREE / WAIT / READY */
    series_t        *s;
    esp_err_t        err;
    ui_series_done_t done;
    void            *user;
} S[SLOTS];
static lv_timer_t *poll_t;

/* data task (or inline from climate_query_series): park the answer */
static void on_series(series_t *s, esp_err_t err, void *user)
{
    const uintptr_t i = (uintptr_t)user;
    if (i >= SLOTS || LOAD_ACQ(&S[i].state) != WAIT) { series_free(s); return; }   /* not ours */
    S[i].s = s;
    S[i].err = s ? err : (err != ESP_OK ? err : ESP_FAIL);
    STORE_REL(&S[i].state, READY);
}

/* LVGL thread */
static void poll_cb(lv_timer_t *t)
{
    bool busy = false;
    for (int i = 0; i < SLOTS; i++) {
        const long st = LOAD_ACQ(&S[i].state);
        if (st == WAIT) { busy = true; continue; }
        if (st != READY) continue;
        ui_series_done_t done = S[i].done;
        series_t *s = S[i].s;
        esp_err_t err = S[i].err;
        void *user = S[i].user;
        S[i].s = NULL;
        STORE_REL(&S[i].state, FREE);
        done(s, err, user);           /* may queue again: that slot is free already */
    }
    if (!busy) {
        for (int i = 0; i < SLOTS; i++)
            if (LOAD_ACQ(&S[i].state) != FREE) { busy = true; break; }
        if (!busy) lv_timer_pause(t);
    }
}

void ui_series_query(metric_id_t m, range_t r, uint8_t periods_back, ui_series_done_t done, void *user)
{
    int i = 0;
    while (i < SLOTS && LOAD_ACQ(&S[i].state) != FREE) i++;
    if (i == SLOTS) { LV_LOG_WARN("ui_series: no free slot"); done(NULL, ESP_ERR_NO_MEM, user); return; }

    if (!poll_t) poll_t = lv_timer_create(poll_cb, POLL_MS, NULL);
    lv_timer_resume(poll_t);
    S[i].done = done;
    S[i].user = user;
    S[i].s = NULL;
    STORE_REL(&S[i].state, WAIT);
    const esp_err_t err = climate_query_series(m, r, periods_back, on_series, (void *)(uintptr_t)i);
    if (err != ESP_OK && LOAD_ACQ(&S[i].state) == WAIT) {        /* refused: no callback will come */
        S[i].err = err;
        STORE_REL(&S[i].state, READY);
    }
}
