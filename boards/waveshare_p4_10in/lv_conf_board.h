// boards/waveshare_p4_10in/lv_conf_board.h - LVGL configuration of this board (plan 21 D5).
//
// The device's configuration (include/lv_conf.h: fonts, widgets, pool size, colour depth) with
// the board's changes, as sim/lvgl/lv_conf_sim.h does for the simulator. Named project-wide by
// LV_CONF_PATH (idf/CMakeLists.txt); its values win over the LVGL Kconfig values (F15).
//   BOARD_HAS_PSRAM  a board fact; include/lv_conf.h is its only reader: LVGL's 96 KiB pool comes
//                    from PSRAM through src/lv_pool_alloc.cpp, as on the S3.
//   LV_USE_OS        LV_OS_NONE: esp_lvgl_port's task and recursive mutex serialise LVGL (as the
//                    spike and the simulator).
//   LV_BUILD_EXAMPLES 0.
// Row D.10 (idf/tools/lv_conf_parity.sh) compares every resolved LV_* macro with the simulator's.
#ifndef LV_CONF_BOARD_H
#define LV_CONF_BOARD_H
#ifndef BOARD_HAS_PSRAM
#define BOARD_HAS_PSRAM 1
#endif
#include "../../include/lv_conf.h"
#undef LV_USE_OS
#define LV_USE_OS LV_OS_NONE
#undef LV_BUILD_EXAMPLES
#define LV_BUILD_EXAMPLES 0
#endif
