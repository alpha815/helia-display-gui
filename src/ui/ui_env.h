/*
 * ui_env.h  -  Debug switches
 */
#pragma once
#include <stdlib.h>

/* read from the environment only in the simulator (HELIA_SIM); unset on the device */
#if HELIA_SIM
#define ui_env(name) ((const char *)getenv(name))
#else
#define ui_env(name) ((const char *)NULL)
#endif
