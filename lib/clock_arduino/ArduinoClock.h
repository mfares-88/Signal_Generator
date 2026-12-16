// lib/clock_arduino/ArduinoClock.h - ports::IClock over the Arduino time functions (cycle 16,
// plan 16 §6.10, G8).
//
// millis() and micros() are esp_timer_get_time() scaled (arduino-esp32 3.3.13
// cores/esp32/esp32-hal-misc.c:204-210, both ARDUINO_ISR_ATTR): they neither block, allocate nor
// log, so nowUs() may be called with interrupts masked (the IClock contract). Task context.
#pragma once
#include <Arduino.h>
#include <stdint.h>

#include "IClock.h"

class ArduinoClock final : public ports::IClock {
 public:
  uint32_t nowMs() override { return (uint32_t)millis(); }
  uint32_t nowUs() override { return (uint32_t)micros(); }
};
