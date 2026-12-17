// boards/waveshare_p4_10in/p4_rotation.h - board-private rotation setter (plan 21 §6.3, D9).
// Never included outside boards/waveshare_p4_10in/ (app_main includes ports/board.h only).
#pragma once

#include <stdint.h>

#include "lvgl.h"

// False when uiRuntimeStart() did not reach step 7, or deg is not 90 or 270. Otherwise: takes the
// port lock, lv_display_set_rotation, releases the lock, and only then writes NVS board/rot and
// commits (the return is the NVS result). Never call it from a task that holds the port lock, from
// an esp_timer callback or from uiRuntimePump(). In this slice its one caller is the bench task.
bool p4RotationSet(uint16_t deg);
// The applied landscape direction (90 or 270); 0 before step 7 of uiRuntimeStart().
uint16_t p4RotationGet();
// The display after a true uiRuntimeStart(), else nullptr.
lv_display_t* p4Display();
