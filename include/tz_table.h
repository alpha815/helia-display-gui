/*
 * tz_table.h  -  Time zone table with POSIX TZ rules
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { TZR_AFRICA, TZR_AMERICAS, TZR_ASIA, TZR_EUROPE, TZR_PACIFIC, TZR_COUNT } tz_region_t;

/* newlib has no zone database: each zone carries its POSIX TZ rule */
typedef struct {
    const char *id;          /* IANA name, what is saved: "Europe/London" */
    const char *city;        /* "London" */
    const char *country;     /* "United Kingdom" */
    uint8_t     region;      /* tz_region_t; within a region the table runs west to east */
    const char *posix;       /* "GMT0BST,M3.5.0/1,M10.5.0" */
} tz_zone_t;

extern const tz_zone_t tz_zones[];
extern const int tz_count;

const char      *tz_region_name(tz_region_t r);       /* "Europe" */
const tz_zone_t *tz_find(const char *id);             /* NULL when not in the table */

/* offset from UTC at that moment, seconds east (+3600 for UTC+1); *dst (may be NULL) = summer time */
int32_t tz_offset_at(const char *posix, time_t utc, bool *dst);

/* "UTC+1", "UTC+5:30", "UTC-3", "UTC" */
void tz_fmt_offset(int32_t off_s, char *buf, int n);

#ifdef __cplusplus
}
#endif
