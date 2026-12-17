// lv_conf_sim.h - the device's LVGL configuration with the two host changes of plan 17 A.2.
// Fonts, widgets, pool size and colour depth are the device's (include/lv_conf.h).
#ifndef LV_CONF_SIM_H
#define LV_CONF_SIM_H
#include "../../include/lv_conf.h"
#undef LV_USE_OS
#define LV_USE_OS LV_OS_NONE
#undef LV_USE_QRCODE
#define LV_USE_QRCODE 1
#undef LV_BUILD_EXAMPLES
#define LV_BUILD_EXAMPLES 0
// An LVGL assertion aborts the run (the device handler halts in a loop).
#undef LV_ASSERT_HANDLER_INCLUDE
#undef LV_ASSERT_HANDLER
#define LV_ASSERT_HANDLER_INCLUDE <stdlib.h>
#define LV_ASSERT_HANDLER abort();
#endif
