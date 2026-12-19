/*
 * units.c  -  Display unit setting and conversions
 */
#include "units.h"

static units_cfg_t U;                           /* zero = metric, 24 h */

void units_set(const units_cfg_t *u) { U = *u; }
const units_cfg_t *units_get(void) { return &U; }
bool units_base(void) { return !U.temp && !U.wind && !U.press && !U.rain && !U.clock_12h; }

float u_temp(float c) { return U.temp == UNIT_TEMP_F ? c * 1.8f + 32 : c; }
float u_tdelta(float dc) { return U.temp == UNIT_TEMP_F ? dc * 1.8f : dc; }

float u_wind(float kmh)
{
    static const float K[UNIT_WIND_COUNT] = {1.0f, 1 / 3.6f, 0.621371f, 0.539957f};
    return kmh * K[U.wind < UNIT_WIND_COUNT ? U.wind : 0];
}

float u_press(float hpa)
{
    static const float K[UNIT_PRESS_COUNT] = {1.0f, 0.750062f, 0.0295300f};
    return hpa * K[U.press < UNIT_PRESS_COUNT ? U.press : 0];
}

float u_rain(float mm) { return U.rain == UNIT_RAIN_IN ? mm / 25.4f : mm; }

const char *u_temp_unit(void) { return U.temp == UNIT_TEMP_F ? "\xC2\xB0""F" : "\xC2\xB0""C"; }
const char *u_wind_unit(void)
{
    static const char *const S[UNIT_WIND_COUNT] = {"km/h", "m/s", "mph", "kn"};
    return S[U.wind < UNIT_WIND_COUNT ? U.wind : 0];
}
const char *u_press_unit(void)
{
    static const char *const S[UNIT_PRESS_COUNT] = {"hPa", "mmHg", "inHg"};
    return S[U.press < UNIT_PRESS_COUNT ? U.press : 0];
}
const char *u_rain_unit(void) { return U.rain == UNIT_RAIN_IN ? "in" : "mm"; }

uint8_t u_wind_dec(void) { return U.wind == UNIT_WIND_MS ? 1 : 0; }
uint8_t u_press_dec(void) { return U.press == UNIT_PRESS_INHG ? 2 : 0; }
uint8_t u_rain_dec(void) { return U.rain == UNIT_RAIN_IN ? 2 : 1; }
