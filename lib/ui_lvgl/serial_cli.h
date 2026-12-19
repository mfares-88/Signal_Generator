// lib/ui_lvgl/serial_cli.h - the USB serial transport (cycle 15, plan 15 §6.8).
//
// A thin adapter: it reads bytes from Serial and hands them to the one dispatcher in
// core/app_core/Dispatch.h, which parses
//   * the legacy single-byte opcodes of the Ardu-Stim GUI (a c C L n N p P R r s S X),
//   * the text verbs (LIST, SELECT, COMPILE, SAVE, LOAD, DELETE, CAPTURE, SWEEP, START, STOP,
//     STALLTEST, STAT, ISRCOST, RPM, COMP),
//   * NDJSON control frames: a line that starts with '{' at a command boundary.
// Everything the commands do goes through the application bus (lib/app_host/AppHost.h).
//
// serialCliPoll() is non-blocking except for the payload waits of r, S and c (2 s, as before).

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// One-shot init. Safe to call after Serial.begin().
void serialCliBegin();

// Pump from loop(): drains pending bytes and runs complete commands. Returns the number of
// commands run in this call (for diagnostics).
int  serialCliPoll();

#ifdef __cplusplus
}
#endif
