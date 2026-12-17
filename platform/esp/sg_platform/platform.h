// platform/esp/sg_platform/platform.h - platform start (plan 21 §6.4).
#pragma once

// The first call of app_main. On core 0 (runOnCore): the console UART driver and the GPIO ISR
// service (gate B4; a failed service only leaves CAPTURE without interrupts). False: the console
// could not be installed; the application continues and nothing can be printed.
bool platformBegin();
