// lib/app_host/AppHost.h - the Host function tables of the dispatcher (cycle 15, plan 15 §6.8).
//
// Binds app::Host (core/app_core/Dispatch.h) to the application bus (ports/AppBus.h) and to the
// pattern library. The two transports (serial CLI, WiFi link) use these tables and nothing else:
// no queue, no storage, no generator.
//
// Task context only. appHostSerial() is used from the Arduino loop task, appHostJson() from the
// wifi_link task. The returned references stay valid for the life of the program.
#pragma once

#include "app_core/Dispatch.h"

// Replies go to the USB serial port (Serial.write of the whole line).
const app::Host& appHostSerial();

// Replies go to `emit`, one NUL-terminated frame per call. `emit` is remembered for the next
// dispatch; call this from the one task that dispatches (the wifi_link task).
const app::Host& appHostJson(void (*emit)(const char*));
