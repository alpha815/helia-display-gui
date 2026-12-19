/*
 * main.c  -  PC simulator entry point
 */
#include "lvgl.h"
#include "hal.h"
#include "ui.h"

#ifdef _WIN32
#include <windows.h>
static void msleep(uint32_t ms) { Sleep(ms); }
#else
#include <unistd.h>
static void msleep(uint32_t ms) { usleep(ms * 1000); }
#endif

int main(void)
{
    lv_init();

    /* before lv_lock(): the Win32 window thread needs the lock while it opens */
    hal_init(1280, 800);

    /* build the UI under the LVGL lock (Win32 runs the window on another thread) */
    lv_lock();

    /* data comes from sim/mock/ */
    ui_init();

    lv_unlock();

    while(1) {
        uint32_t idle_ms = lv_timer_handler();
        if(idle_ms == LV_NO_TIMER_READY) idle_ms = LV_DEF_REFR_PERIOD;
        msleep(idle_ms);
    }

    return 0;
}
