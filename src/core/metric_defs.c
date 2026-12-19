/*
 * metric_defs.c  -  Metric table: units, levels and colours
 */
#include "metric_defs.h"
#include "units.h"
#include <math.h>
#include <stdio.h>

/* air level ramp */
#define A0 0x5BE38F
#define A1 0xC7E35B
#define A2 0xFFC145
#define A3 0xFF8A4C
#define A4 0xFF5C6C
#define A5 0xB06BFF

#define N(a) (uint8_t)(sizeof(a) / sizeof((a)[0]))

static const metric_level_t L_CO2[] = {
    {0, "Excellent", A0, "Fresh air"}, {800, "Good", A1, "Fine for now"}, {1200, "Stuffy", A2, "Open a window"},
    {1600, "Poor", A3, "Ventilate now"}, {2500, "Bad", A4, "Ventilate now"},
};
/* PM2.5 / PM10 / AQI: US EPA categories */
#define EPA(c1, c2, c3, c4, c5) { \
    {0, "Good", A0, "Very clean"}, {c1, "Moderate", A1, "Acceptable"}, {c2, "Sensitive", A2, "Sensitive people take care"}, \
    {c3, "Unhealthy", A3, "Close windows, run purifier"}, {c4, "Very unhealthy", A4, "Run purifier"}, {c5, "Hazardous", A5, "Run purifier"} }
static const metric_level_t L_PM25[] = EPA(12.1f, 35.5f, 55.5f, 150.5f, 250.5f);
static const metric_level_t L_PM10[] = EPA(55, 155, 255, 355, 425);
static const metric_level_t L_AQI[]  = EPA(50.5f, 100.5f, 150.5f, 200.5f, 300.5f);
/* PM1 / PM4 have no official categories: follow the PM2.5 scale */

/* comfort on the heat index (warm side: NWS heat categories) */
static const metric_level_t L_COMFORT[] = {
    {-99, "Freezing", 0xE6EBFF, "Bundle up"}, {0, "Cold", 0xAFC6FF, "Wear a warm layer"}, {10, "Cool", 0x7FE6E2, "A light jacket"},
    {18, "Comfortable", 0x5BE38F, "Just right"}, {24, "Warm", 0xC7E35B, "Pleasantly warm"}, {26.7f, "Caution", 0xFFC145, "Stay hydrated"},
    {32.2f, "Extreme caution", 0xFF8A4C, "Limit exertion"}, {39.4f, "Danger", 0xFF5C6C, "Avoid the heat"},
    {51.7f, "Extreme danger", 0xB06BFF, "Stay cool indoors"},
};

#define SRC_OF(grp) (grp[0] == 'B' ? SRC_BEDROOM : SRC_STATION)
#define LEVEL(grp, nm, tt, un, dec, hue, lv) { grp, nm, tt, un, dec, MK_LEVEL, hue, lv, N(lv), M_COUNT, false, SRC_OF(grp) }
#define COMFORT(grp, nm, tt, un, dec, hue, from) { grp, nm, tt, un, dec, MK_COMFORT, hue, NULL, 0, from, false, SRC_OF(grp) }
#define OWN(grp, nm, tt, un, dec, hue, sum) { grp, nm, tt, un, dec, MK_OWN, hue, NULL, 0, M_COUNT, sum, SRC_OF(grp) }
#define AIR(nm, tt, un, hue, lv) { "Outside", nm, tt, un, 0, MK_LEVEL, hue, lv, N(lv), M_COUNT, false, SRC_OUT_AIR }

static const metric_def_t DEFS[M_COUNT] = {
    [M_IN_AQI]   = LEVEL("Bedroom", "AQI", "Air quality index", "AQI", 0, 0xB9E87A, L_AQI),
    [M_IN_CO2]   = LEVEL("Bedroom", "CO\xE2\x82\x82", "Carbon dioxide", "ppm", 0, 0x9EE6A8, L_CO2),
    [M_IN_PM25]  = LEVEL("Bedroom", "PM2.5", "Particles PM2.5", "\xC2\xB5g/m\xC2\xB3", 0, 0xF5B8D6, L_PM25),
    [M_IN_PM10]  = LEVEL("Bedroom", "PM10", "Particles PM10", "\xC2\xB5g/m\xC2\xB3", 0, 0xEBC79E, L_PM10),
    [M_IN_PM1]   = LEVEL("Bedroom", "PM1", "Particles PM1", "\xC2\xB5g/m\xC2\xB3", 0, 0xF2C2E6, L_PM25),
    [M_IN_PM4]   = LEVEL("Bedroom", "PM4", "Particles PM4", "\xC2\xB5g/m\xC2\xB3", 0, 0xF0C0B4, L_PM25),
    [M_IN_TEMP]  = COMFORT("Bedroom", "Temperature", "Temperature", "\xC2\xB0""C", 1, 0xFFB547, M_IN_HEAT),
    [M_IN_HUM]   = COMFORT("Bedroom", "Humidity", "Humidity", "%", 0, 0x6FD6FF, M_IN_HEAT),
    [M_IN_HEAT]  = COMFORT("Bedroom", "Feels like", "Heat index", "\xC2\xB0""C", 1, 0xFFB547, M_IN_HEAT),
    [M_OUT_TEMP] = COMFORT("Outside", "Temperature", "Temperature", "\xC2\xB0""C", 1, 0xFFB547, M_OUT_HEAT),
    [M_OUT_HUM]  = COMFORT("Outside", "Humidity", "Humidity", "%", 0, 0x6FD6FF, M_OUT_HEAT),
    [M_OUT_HEAT] = COMFORT("Outside", "Feels like", "Heat index", "\xC2\xB0""C", 1, 0xFFB547, M_OUT_HEAT),
    [M_OUT_PRESS] = OWN("Outside", "Pressure", "Pressure", "hPa", 0, 0xC9B0FF, false),
    [M_OUT_WIND] = OWN("Outside", "Wind", "Wind speed", "km/h", 0, 0x7FEBD0, false),
    [M_OUT_GUST] = OWN("Outside", "Gust", "Wind gust", "km/h", 0, 0x7FEBD0, false),
    [M_OUT_WDIR] = OWN("Outside", "Direction", "Wind direction", "\xC2\xB0", 0, 0x7FEBD0, false),
    [M_OUT_RAIN] = OWN("Outside", "Rain", "Rain", "mm", 1, 0x8EB8FF, true),
    [M_OUT_LUX]  = OWN("Outside", "Light", "Daylight", "lx", 0, 0xFFE066, false),
    [M_OUT_DEW]  = OWN("Outside", "Dew point", "Dew point", "\xC2\xB0""C", 1, 0x9FD8FF, false),
    [M_OUT_PM25] = AIR("PM2.5", "Outdoor PM2.5", "\xC2\xB5g/m\xC2\xB3", 0xF5B8D6, L_PM25),
    [M_OUT_PM10] = AIR("PM10", "Outdoor PM10", "\xC2\xB5g/m\xC2\xB3", 0xEBC79E, L_PM10),
    [M_OUT_PM1]  = AIR("PM1", "Outdoor PM1", "\xC2\xB5g/m\xC2\xB3", 0xF2C2E6, L_PM25),   /* no scale of its own: PM2.5's */
    [M_OUT_AQI]  = AIR("AQI", "Outdoor air quality index", "AQI", 0xB9E87A, L_AQI),
};

const char *metric_src_name(metric_src_t s)
{
    static const char *const N_[SRC_COUNT] = {"Bedroom sensor", "Weather station", "Outdoor air sensor"};
    return s < SRC_COUNT ? N_[s] : "?";
}

const metric_def_t *metric_def(metric_id_t id) { return &DEFS[id]; }

static const metric_level_t *pick(const metric_level_t *lv, uint8_t n, float v)
{
    if (!lv || !n || !isfinite(v)) return NULL;
    const metric_level_t *r = &lv[0];
    for (uint8_t i = 1; i < n; i++)
        if (v >= lv[i].from) r = &lv[i];
    return r;
}

const metric_level_t *metric_level(metric_id_t id, float v)
{
    return DEFS[id].kind == MK_LEVEL ? pick(DEFS[id].levels, DEFS[id].n_levels, v) : NULL;
}

const metric_level_t *comfort_level(float hi) { return pick(L_COMFORT, N(L_COMFORT), hi); }

const metric_level_t *comfort_levels(uint8_t *n)
{
    if (n) *n = N(L_COMFORT);
    return L_COMFORT;
}

/* ---------------------------------------------------------------- display units */
typedef enum { DIM_NONE, DIM_TEMP, DIM_WIND, DIM_PRESS, DIM_RAIN } dim_t;
static dim_t dim_of(metric_id_t id)
{
    switch (id) {
    case M_IN_TEMP: case M_IN_HEAT: case M_OUT_TEMP: case M_OUT_HEAT: case M_OUT_DEW: return DIM_TEMP;
    case M_OUT_WIND: case M_OUT_GUST: return DIM_WIND;
    case M_OUT_PRESS: return DIM_PRESS;
    case M_OUT_RAIN: return DIM_RAIN;
    default: return DIM_NONE;
    }
}

bool metric_converted(metric_id_t id)
{
    const units_cfg_t *u = units_get();
    switch (dim_of(id)) {
    case DIM_TEMP: return u->temp != UNIT_TEMP_C;
    case DIM_WIND: return u->wind != UNIT_WIND_KMH;
    case DIM_PRESS: return u->press != UNIT_PRESS_HPA;
    case DIM_RAIN: return u->rain != UNIT_RAIN_MM;
    default: return false;
    }
}

float metric_conv(metric_id_t id, float v)
{
    switch (dim_of(id)) {
    case DIM_TEMP: return u_temp(v);
    case DIM_WIND: return u_wind(v);
    case DIM_PRESS: return u_press(v);
    case DIM_RAIN: return u_rain(v);
    default: return v;
    }
}

float metric_conv_delta(metric_id_t id, float dv)
{
    return dim_of(id) == DIM_TEMP ? u_tdelta(dv) : metric_conv(id, dv);
}

const char *metric_unit(metric_id_t id)
{
    switch (dim_of(id)) {
    case DIM_TEMP: return u_temp_unit();
    case DIM_WIND: return u_wind_unit();
    case DIM_PRESS: return u_press_unit();
    case DIM_RAIN: return u_rain_unit();
    default: return DEFS[id].unit;
    }
}

uint8_t metric_decimals(metric_id_t id)
{
    switch (dim_of(id)) {
    case DIM_WIND: return u_wind_dec();
    case DIM_PRESS: return u_press_dec();
    case DIM_RAIN: return u_rain_dec();
    default: return DEFS[id].decimals;
    }
}

void metric_fmt(metric_id_t id, float v, char *buf, size_t n)
{
    if (!isfinite(v)) { snprintf(buf, n, "--"); return; }
    snprintf(buf, n, "%.*f", metric_decimals(id), (double)metric_conv(id, v));
}

const char *wind_dir_name(float deg)
{
    static const char *const nm[] = {"N","NNE","NE","ENE","E","ESE","SE","SSE",
                                     "S","SSW","SW","WSW","W","WNW","NW","NNW"};
    deg = fmodf(deg, 360.0f);
    if (deg < 0) deg += 360.0f;
    return nm[(int)((deg + 11.25f) / 22.5f) % 16];
}

const char *beaufort_name(float kmh)
{
    static const struct { float lt; const char *n; } b[] = {
        {1, "Calm"}, {6, "Light air"}, {12, "Light breeze"}, {20, "Gentle breeze"}, {29, "Moderate breeze"},
        {39, "Fresh breeze"}, {50, "Strong breeze"}, {62, "Near gale"}, {75, "Gale"}, {89, "Strong gale"}, {103, "Storm"},
    };
    for (size_t i = 0; i < sizeof(b) / sizeof(b[0]); i++)
        if (kmh < b[i].lt) return b[i].n;
    return "Violent storm";
}
