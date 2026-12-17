// platform/esp/sg_platform/core_run.h - run a set-up function on a chosen core (plan 21 §6.4, D8).
//
// Drivers allocate their interrupt on the core of the task that installs them (F23), so every
// driver whose interrupt must stay off core 1 (the pulse engine's core) is installed through this.
#pragma once

#include <stdint.h>

// Runs fn(arg) once in a task pinned to `core`, at the caller's priority, and returns when fn has
// returned. False: the task could not be created (fn did not run). Task context only; never from
// an ISR, an esp_timer callback or with the scheduler suspended.
bool runOnCore(int core, void (*fn)(void*), void* arg, uint32_t stack_bytes);
