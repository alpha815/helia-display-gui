/*
 * units.h  -  Display units
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* values stay in base units (°C, km/h, hPa, mm); only what is shown is converted */
typedef enum { UNIT_TEMP_C, UNIT_TEMP_F, UNIT_TEMP_COUNT } unit_temp_t;
typedef enum { UNIT_WIND_KMH, UNIT_WIND_MS, UNIT_WIND_MPH, UNIT_WIND_KN, UNIT_WIND_COUNT } unit_wind_t;
typedef enum { UNIT_PRESS_HPA, UNIT_PRESS_MMHG, UNIT_PRESS_INHG, UNIT_PRESS_COUNT } unit_press_t;
typedef enum { UNIT_RAIN_MM, UNIT_RAIN_IN, UNIT_RAIN_COUNT } unit_rain_t;

typedef struct {
    uint8_t temp, wind, press, rain;     /* unit_*_t */
    bool    clock_12h;
} units_cfg_t;

void               units_set(const units_cfg_t *u);
const units_cfg_t *units_get(void);
bool               units_base(void);           /* everything metric, 24 h */

/* base -> shown */
float u_temp(float c);
float u_tdelta(float dc);                       /* a temperature difference (no offset) */
float u_wind(float kmh);
float u_press(float hpa);
float u_rain(float mm);

const char *u_temp_unit(void);                  /* "°C" / "°F" */
const char *u_wind_unit(void);                  /* "km/h" "m/s" "mph" "kn" */
const char *u_press_unit(void);                 /* "hPa" "mmHg" "inHg" */
const char *u_rain_unit(void);                  /* "mm" "in" */
uint8_t     u_wind_dec(void);
uint8_t     u_press_dec(void);
uint8_t     u_rain_dec(void);

#ifdef __cplusplus
}
#endif
