/*
 * tz_table.c  -  Time zone table and POSIX rule evaluation
 */
#include "tz_table.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EU_C "CET-1CEST,M3.5.0,M10.5.0/3"
#define EU_E "EET-2EEST,M3.5.0/3,M10.5.0/4"
#define US_E "EST5EDT,M3.2.0,M11.1.0"
#define US_C "CST6CDT,M3.2.0,M11.1.0"
#define US_M "MST7MDT,M3.2.0,M11.1.0"
#define US_P "PST8PDT,M3.2.0,M11.1.0"
#define AU_E "AEST-10AEDT,M10.1.0,M4.1.0/3"

/* rules from the IANA-derived posix_tz_db table; names ASCII only (the fonts have no accents) */
const tz_zone_t tz_zones[] = {
    /* Africa */
    {"Africa/Dakar", "Dakar", "Senegal", TZR_AFRICA, "GMT0"},
    {"Africa/Accra", "Accra", "Ghana", TZR_AFRICA, "GMT0"},
    {"Africa/Casablanca", "Casablanca", "Morocco", TZR_AFRICA, "<+01>-1"},
    {"Africa/Algiers", "Algiers", "Algeria", TZR_AFRICA, "CET-1"},
    {"Africa/Tunis", "Tunis", "Tunisia", TZR_AFRICA, "CET-1"},
    {"Africa/Lagos", "Lagos", "Nigeria", TZR_AFRICA, "WAT-1"},
    {"Africa/Kinshasa", "Kinshasa", "DR Congo", TZR_AFRICA, "WAT-1"},
    {"Africa/Tripoli", "Tripoli", "Libya", TZR_AFRICA, "EET-2"},
    {"Africa/Cairo", "Cairo", "Egypt", TZR_AFRICA, "EET-2EEST,M4.5.5/0,M10.5.4/24"},
    {"Africa/Khartoum", "Khartoum", "Sudan", TZR_AFRICA, "CAT-2"},
    {"Africa/Harare", "Harare", "Zimbabwe", TZR_AFRICA, "CAT-2"},
    {"Africa/Johannesburg", "Johannesburg", "South Africa", TZR_AFRICA, "SAST-2"},
    {"Africa/Addis_Ababa", "Addis Ababa", "Ethiopia", TZR_AFRICA, "EAT-3"},
    {"Africa/Nairobi", "Nairobi", "Kenya", TZR_AFRICA, "EAT-3"},
    {"Africa/Dar_es_Salaam", "Dar es Salaam", "Tanzania", TZR_AFRICA, "EAT-3"},
    {"Indian/Mauritius", "Port Louis", "Mauritius", TZR_AFRICA, "<+04>-4"},

    /* Americas */
    {"Pacific/Honolulu", "Honolulu", "Hawaii, USA", TZR_AMERICAS, "HST10"},
    {"America/Anchorage", "Anchorage", "Alaska, USA", TZR_AMERICAS, "AKST9AKDT,M3.2.0,M11.1.0"},
    {"America/Los_Angeles", "Los Angeles", "USA", TZR_AMERICAS, US_P},
    {"America/Vancouver", "Vancouver", "Canada", TZR_AMERICAS, US_P},
    {"America/Tijuana", "Tijuana", "Mexico", TZR_AMERICAS, US_P},
    {"America/Phoenix", "Phoenix", "Arizona, USA", TZR_AMERICAS, "MST7"},
    {"America/Denver", "Denver", "USA", TZR_AMERICAS, US_M},
    {"America/Edmonton", "Calgary", "Canada", TZR_AMERICAS, US_M},
    {"America/Chicago", "Chicago", "USA", TZR_AMERICAS, US_C},
    {"America/Winnipeg", "Winnipeg", "Canada", TZR_AMERICAS, US_C},
    {"America/Mexico_City", "Mexico City", "Mexico", TZR_AMERICAS, "CST6"},
    {"America/Guatemala", "Guatemala City", "Guatemala", TZR_AMERICAS, "CST6"},
    {"America/Costa_Rica", "San Jose", "Costa Rica", TZR_AMERICAS, "CST6"},
    {"America/New_York", "New York", "USA", TZR_AMERICAS, US_E},
    {"America/Toronto", "Toronto", "Canada", TZR_AMERICAS, US_E},
    {"America/Havana", "Havana", "Cuba", TZR_AMERICAS, "CST5CDT,M3.2.0/0,M11.1.0/1"},
    {"America/Panama", "Panama City", "Panama", TZR_AMERICAS, "EST5"},
    {"America/Bogota", "Bogota", "Colombia", TZR_AMERICAS, "<-05>5"},
    {"America/Lima", "Lima", "Peru", TZR_AMERICAS, "<-05>5"},
    {"America/Halifax", "Halifax", "Canada", TZR_AMERICAS, "AST4ADT,M3.2.0,M11.1.0"},
    {"America/Puerto_Rico", "San Juan", "Puerto Rico", TZR_AMERICAS, "AST4"},
    {"America/Santo_Domingo", "Santo Domingo", "Dominican Republic", TZR_AMERICAS, "AST4"},
    {"America/Caracas", "Caracas", "Venezuela", TZR_AMERICAS, "<-04>4"},
    {"America/La_Paz", "La Paz", "Bolivia", TZR_AMERICAS, "<-04>4"},
    {"America/Santiago", "Santiago", "Chile", TZR_AMERICAS, "<-04>4<-03>,M9.1.6/24,M4.1.6/24"},
    {"America/St_Johns", "St. John's", "Newfoundland, Canada", TZR_AMERICAS, "NST3:30NDT,M3.2.0,M11.1.0"},
    {"America/Sao_Paulo", "Sao Paulo", "Brazil", TZR_AMERICAS, "<-03>3"},
    {"America/Argentina/Buenos_Aires", "Buenos Aires", "Argentina", TZR_AMERICAS, "<-03>3"},
    {"America/Montevideo", "Montevideo", "Uruguay", TZR_AMERICAS, "<-03>3"},

    /* Asia */
    {"Asia/Jerusalem", "Jerusalem", "Israel", TZR_ASIA, "IST-2IDT,M3.4.4/26,M10.5.0"},
    {"Asia/Beirut", "Beirut", "Lebanon", TZR_ASIA, "EET-2EEST,M3.5.0/0,M10.5.0/0"},
    {"Asia/Amman", "Amman", "Jordan", TZR_ASIA, "<+03>-3"},
    {"Asia/Baghdad", "Baghdad", "Iraq", TZR_ASIA, "<+03>-3"},
    {"Asia/Riyadh", "Riyadh", "Saudi Arabia", TZR_ASIA, "<+03>-3"},
    {"Asia/Kuwait", "Kuwait City", "Kuwait", TZR_ASIA, "<+03>-3"},
    {"Asia/Qatar", "Doha", "Qatar", TZR_ASIA, "<+03>-3"},
    {"Asia/Tehran", "Tehran", "Iran", TZR_ASIA, "<+0330>-3:30"},
    {"Asia/Dubai", "Dubai", "United Arab Emirates", TZR_ASIA, "<+04>-4"},
    {"Asia/Muscat", "Muscat", "Oman", TZR_ASIA, "<+04>-4"},
    {"Asia/Baku", "Baku", "Azerbaijan", TZR_ASIA, "<+04>-4"},
    {"Asia/Tbilisi", "Tbilisi", "Georgia", TZR_ASIA, "<+04>-4"},
    {"Asia/Kabul", "Kabul", "Afghanistan", TZR_ASIA, "<+0430>-4:30"},
    {"Asia/Karachi", "Karachi", "Pakistan", TZR_ASIA, "PKT-5"},
    {"Asia/Tashkent", "Tashkent", "Uzbekistan", TZR_ASIA, "<+05>-5"},
    {"Asia/Almaty", "Almaty", "Kazakhstan", TZR_ASIA, "<+05>-5"},
    {"Asia/Yekaterinburg", "Yekaterinburg", "Russia", TZR_ASIA, "<+05>-5"},
    {"Asia/Kolkata", "Kolkata", "India", TZR_ASIA, "IST-5:30"},
    {"Asia/Colombo", "Colombo", "Sri Lanka", TZR_ASIA, "<+0530>-5:30"},
    {"Asia/Kathmandu", "Kathmandu", "Nepal", TZR_ASIA, "<+0545>-5:45"},
    {"Asia/Dhaka", "Dhaka", "Bangladesh", TZR_ASIA, "<+06>-6"},
    {"Asia/Yangon", "Yangon", "Myanmar", TZR_ASIA, "<+0630>-6:30"},
    {"Asia/Bangkok", "Bangkok", "Thailand", TZR_ASIA, "<+07>-7"},
    {"Asia/Ho_Chi_Minh", "Ho Chi Minh City", "Vietnam", TZR_ASIA, "<+07>-7"},
    {"Asia/Jakarta", "Jakarta", "Indonesia", TZR_ASIA, "WIB-7"},
    {"Asia/Novosibirsk", "Novosibirsk", "Russia", TZR_ASIA, "<+07>-7"},
    {"Asia/Shanghai", "Beijing", "China", TZR_ASIA, "CST-8"},
    {"Asia/Hong_Kong", "Hong Kong", "China", TZR_ASIA, "HKT-8"},
    {"Asia/Taipei", "Taipei", "Taiwan", TZR_ASIA, "CST-8"},
    {"Asia/Singapore", "Singapore", "Singapore", TZR_ASIA, "<+08>-8"},
    {"Asia/Kuala_Lumpur", "Kuala Lumpur", "Malaysia", TZR_ASIA, "<+08>-8"},
    {"Asia/Manila", "Manila", "Philippines", TZR_ASIA, "PST-8"},
    {"Asia/Seoul", "Seoul", "South Korea", TZR_ASIA, "KST-9"},
    {"Asia/Tokyo", "Tokyo", "Japan", TZR_ASIA, "JST-9"},
    {"Asia/Vladivostok", "Vladivostok", "Russia", TZR_ASIA, "<+10>-10"},

    /* Europe */
    {"Atlantic/Reykjavik", "Reykjavik", "Iceland", TZR_EUROPE, "GMT0"},
    {"Etc/UTC", "UTC", "No time zone, no summer time", TZR_EUROPE, "UTC0"},
    {"Europe/London", "London", "United Kingdom", TZR_EUROPE, "GMT0BST,M3.5.0/1,M10.5.0"},
    {"Europe/Dublin", "Dublin", "Ireland", TZR_EUROPE, "GMT0IST,M3.5.0/1,M10.5.0"},
    {"Europe/Lisbon", "Lisbon", "Portugal", TZR_EUROPE, "WET0WEST,M3.5.0/1,M10.5.0"},
    {"Europe/Madrid", "Madrid", "Spain", TZR_EUROPE, EU_C},
    {"Europe/Paris", "Paris", "France", TZR_EUROPE, EU_C},
    {"Europe/Brussels", "Brussels", "Belgium", TZR_EUROPE, EU_C},
    {"Europe/Amsterdam", "Amsterdam", "Netherlands", TZR_EUROPE, EU_C},
    {"Europe/Zurich", "Zurich", "Switzerland", TZR_EUROPE, EU_C},
    {"Europe/Rome", "Rome", "Italy", TZR_EUROPE, EU_C},
    {"Europe/Berlin", "Berlin", "Germany", TZR_EUROPE, EU_C},
    {"Europe/Copenhagen", "Copenhagen", "Denmark", TZR_EUROPE, EU_C},
    {"Europe/Oslo", "Oslo", "Norway", TZR_EUROPE, EU_C},
    {"Europe/Stockholm", "Stockholm", "Sweden", TZR_EUROPE, EU_C},
    {"Europe/Prague", "Prague", "Czechia", TZR_EUROPE, EU_C},
    {"Europe/Vienna", "Vienna", "Austria", TZR_EUROPE, EU_C},
    {"Europe/Warsaw", "Warsaw", "Poland", TZR_EUROPE, EU_C},
    {"Europe/Budapest", "Budapest", "Hungary", TZR_EUROPE, EU_C},
    {"Europe/Belgrade", "Belgrade", "Serbia", TZR_EUROPE, EU_C},
    {"Europe/Athens", "Athens", "Greece", TZR_EUROPE, EU_E},
    {"Europe/Sofia", "Sofia", "Bulgaria", TZR_EUROPE, EU_E},
    {"Europe/Bucharest", "Bucharest", "Romania", TZR_EUROPE, EU_E},
    {"Europe/Kyiv", "Kyiv", "Ukraine", TZR_EUROPE, EU_E},
    {"Europe/Helsinki", "Helsinki", "Finland", TZR_EUROPE, EU_E},
    {"Europe/Istanbul", "Istanbul", "Turkey", TZR_EUROPE, "<+03>-3"},
    {"Europe/Minsk", "Minsk", "Belarus", TZR_EUROPE, "<+03>-3"},
    {"Europe/Moscow", "Moscow", "Russia", TZR_EUROPE, "MSK-3"},

    /* Australia and the Pacific */
    {"Australia/Perth", "Perth", "Australia", TZR_PACIFIC, "AWST-8"},
    {"Australia/Darwin", "Darwin", "Australia", TZR_PACIFIC, "ACST-9:30"},
    {"Australia/Adelaide", "Adelaide", "Australia", TZR_PACIFIC, "ACST-9:30ACDT,M10.1.0,M4.1.0/3"},
    {"Australia/Brisbane", "Brisbane", "Australia", TZR_PACIFIC, "AEST-10"},
    {"Australia/Sydney", "Sydney", "Australia", TZR_PACIFIC, AU_E},
    {"Australia/Melbourne", "Melbourne", "Australia", TZR_PACIFIC, AU_E},
    {"Australia/Hobart", "Hobart", "Australia", TZR_PACIFIC, AU_E},
    {"Pacific/Guam", "Hagatna", "Guam", TZR_PACIFIC, "ChST-10"},
    {"Pacific/Port_Moresby", "Port Moresby", "Papua New Guinea", TZR_PACIFIC, "<+10>-10"},
    {"Pacific/Noumea", "Noumea", "New Caledonia", TZR_PACIFIC, "<+11>-11"},
    {"Pacific/Fiji", "Suva", "Fiji", TZR_PACIFIC, "<+12>-12"},
    {"Pacific/Auckland", "Auckland", "New Zealand", TZR_PACIFIC, "NZST-12NZDT,M9.5.0,M4.1.0/3"},
    {"Pacific/Tongatapu", "Nuku'alofa", "Tonga", TZR_PACIFIC, "<+13>-13"},
    {"Pacific/Apia", "Apia", "Samoa", TZR_PACIFIC, "<+13>-13"},
};
const int tz_count = (int)(sizeof(tz_zones) / sizeof(tz_zones[0]));

const char *tz_region_name(tz_region_t r)
{
    static const char *const N[TZR_COUNT] = {"Africa", "Americas", "Asia", "Europe", "Pacific"};
    return r < TZR_COUNT ? N[r] : "";
}

const tz_zone_t *tz_find(const char *id)
{
    if (!id) return NULL;
    for (int i = 0; i < tz_count; i++)
        if (!strcmp(tz_zones[i].id, id)) return &tz_zones[i];
    return NULL;
}

/* ---------------------------------------------------------------- POSIX rule evaluation */
/* days since 1970-01-01 (proleptic Gregorian) */
static long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

static int year_of(long days)
{
    days += 719468;
    const long era = (days >= 0 ? days : days - 146096) / 146097;
    const unsigned doe = (unsigned)(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    return (int)(yoe + era * 400) + (mp >= 10);
}

static int mdays(int y, int m)
{
    static const int D[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return m == 2 && leap ? 29 : D[m - 1];
}

static const char *skip_name(const char *p)
{
    if (*p == '<') {
        while (*p && *p != '>') p++;
        return *p ? p + 1 : p;
    }
    while (isalpha((unsigned char)*p)) p++;
    return p;
}

/* [+-]h[:mm[:ss]] in seconds */
static const char *hms(const char *p, int32_t *out)
{
    int sign = 1;
    if (*p == '+' || *p == '-') sign = *p++ == '-' ? -1 : 1;
    int32_t v = (int32_t)strtol(p, (char **)&p, 10) * 3600;
    if (*p == ':') { v += (int32_t)strtol(p + 1, (char **)&p, 10) * 60; }
    if (*p == ':') { v += (int32_t)strtol(p + 1, (char **)&p, 10); }
    *out = sign * v;
    return p;
}

typedef struct { int m, w, d; int32_t t; } rule_t;

static const char *rule(const char *p, rule_t *r)
{
    r->m = r->w = 0;
    r->t = 7200;
    if (*p != 'M') return NULL;                                  /* only "Mm.w.d" in the table */
    r->m = (int)strtol(p + 1, (char **)&p, 10);
    if (*p++ != '.') return NULL;
    r->w = (int)strtol(p, (char **)&p, 10);
    if (*p++ != '.') return NULL;
    r->d = (int)strtol(p, (char **)&p, 10);
    if (*p == '/') p = hms(p + 1, &r->t);
    return r->m >= 1 && r->m <= 12 ? p : NULL;
}

/* the local day a rule falls on, as days since the epoch */
static long rule_day(int y, const rule_t *r)
{
    const long first = days_from_civil(y, r->m, 1);
    const int wd1 = (int)(((first + 4) % 7 + 7) % 7);            /* 1970-01-01 was a Thursday */
    int day = 1 + (r->d - wd1 + 7) % 7 + (r->w - 1) * 7;
    while (day > mdays(y, r->m)) day -= 7;
    return days_from_civil(y, r->m, day);
}

int32_t tz_offset_at(const char *posix, time_t utc, bool *dst)
{
    if (dst) *dst = false;
    if (!posix) return 0;
    int32_t std_w, dst_w;
    const char *p = hms(skip_name(posix), &std_w);
    const int32_t std_e = -std_w;                                 /* POSIX counts west */
    if (!*p) return std_e;
    p = skip_name(p);
    int32_t dst_e = std_e + 3600;
    if (*p && *p != ',') { p = hms(p, &dst_w); dst_e = -dst_w; }
    rule_t a, b;
    if (*p != ',' || !(p = rule(p + 1, &a)) || *p != ',' || !rule(p + 1, &b)) return std_e;

    const int y = year_of((long)((utc + std_e) / 86400));
    const time_t on = (time_t)rule_day(y, &a) * 86400 + a.t - std_e;      /* given in standard time */
    const time_t off = (time_t)rule_day(y, &b) * 86400 + b.t - dst_e;     /* given in summer time */
    const bool s = on < off ? utc >= on && utc < off : !(utc >= off && utc < on);  /* south: wraps */
    if (dst) *dst = s;
    return s ? dst_e : std_e;
}

void tz_fmt_offset(int32_t off_s, char *buf, int n)
{
    if (!off_s) { snprintf(buf, (size_t)n, "UTC"); return; }
    const int32_t a = off_s < 0 ? -off_s : off_s, h = a / 3600, m = a / 60 % 60;
    if (m) snprintf(buf, (size_t)n, "UTC%c%d:%02d", off_s < 0 ? '-' : '+', (int)h, (int)m);
    else snprintf(buf, (size_t)n, "UTC%c%d", off_s < 0 ? '-' : '+', (int)h);
}
