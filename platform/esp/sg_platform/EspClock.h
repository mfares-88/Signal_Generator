// platform/esp/sg_platform/EspClock.h - ports::IClock over esp_timer (plan 21 §6.4, D4; the IDF
// twin of lib/clock_arduino/ArduinoClock.h).
//
// esp_timer_get_time (esp_timer/include/esp_timer.h) is esp_timer_impl_get_time in IRAM
// (CONFIG_ESP_TIMER_IN_IRAM, F9): it neither blocks, allocates nor logs, so nowUs() may be called
// with interrupts masked (the IClock contract). nowMs() divides a 64-bit value: task context.
#pragma once

#include <stdint.h>

#include "IClock.h"
#include "esp_timer.h"

class EspClock final : public ports::IClock {
 public:
  uint32_t nowMs() override { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }
  uint32_t nowUs() override { return static_cast<uint32_t>(esp_timer_get_time()); }
};
