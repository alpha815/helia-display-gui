/*
 * mock_fixture.h  -  Simulator fixture data source
 */
#pragma once
#include <time.h>
#include <stdbool.h>

/* local-time helpers (Windows has no localtime_r) */
static inline void mock_localtime(time_t t, struct tm *out)
{
#ifdef _WIN32
    localtime_s(out, &t);
#else
    localtime_r(&t, out);
#endif
}

/* Fixture moment: Sun 6 Dec 2026 11:08 local. */
time_t mock_fixture_t0(void);        /* the fixture "now" */
time_t mock_fixture_midnight(void);  /* 00:00 of the fixture day */
double mock_minute_of_day(time_t t); /* local minutes since midnight */
int    mock_day_index(time_t t);     /* 0 = fixture day, -1 = the day before ... */

/* SIM_WX=<theme>: override the current condition to preview a sky theme; NULL when not set */
const char *mock_sim_wx(void);
/* SIM_OFFLINE=station,bedroom,outair,owm,db: those sources stopped reporting 17 min ago;
 * SIM_OFFLINE_FOR=n: only for the first n seconds */
bool mock_offline(const char *src);
#define MOCK_OFFLINE_S (17 * 60)
/* SIM_OUTAIR=1: the outdoor PM sensor is installed and reporting */
bool mock_outair(void);
/* SIM_RAINGAUGE=1: the station has a rain gauge (else rain comes from the forecast) */
bool mock_raingauge(void);
int mock_sim_wx_minute(void);  /* SIM_WX theme moment in minutes, -1 if none */
float mock_sim_wx_temp(void);   /* SIM_WX theme temperature, NAN if none */
/* SIM_FIRSTBOOT=1: a new display. sim_source("db" | "owm"): 0 waiting, 1 connecting,
 * 2 connected, no data yet (database), 3 data in */
bool sim_firstboot(void);
int  sim_source(const char *src);
