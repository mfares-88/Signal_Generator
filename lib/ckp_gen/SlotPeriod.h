// SlotPeriod.h - table-engine slot period in timer ticks (pure maths, host-testable).
//
// Header-only, constexpr, no board or chip symbol. The only include is <stdint.h> so the
// file can move into core/ unchanged. This is the ONE definition of the slot-period formula
// and of the GPTimer resolution the table engine requests.
//
//   N        = 60 * timer_hz * table_degrees
//   D        = 360 * rpm * slot_count
//   ticks    = (N + D/2) / D                      (round half up)
//   minTicks = max(1, ceil(timer_hz / 1 MHz))     (never shorter than 1 us)
//   ticks    = max(ticks, minTicks)
//   D == 0 or timer_hz == 0 -> 0 (invalid; the caller must not program the timer)
#pragma once
#include <stdint.h>

namespace slot_period {

// GPTimer resolution requested on the ESP32-S3 (APB 80 MHz / prescale 2): 25 ns per tick.
constexpr uint32_t kTimerHz = 40000000u;

// Alarm value programmed before the first apply(): 1 ms.
constexpr uint64_t kPlaceholderTicks = kTimerHz / 1000u;

// Shortest slot period in ticks: 1 us rounded up to whole ticks, never below 1 tick.
constexpr uint64_t minTicks(uint32_t timer_hz) noexcept {
  const uint64_t t = ((uint64_t)timer_hz + 999999u) / 1000000u;
  return t > 1u ? t : 1u;
}

// Timer ticks per table slot (round to nearest, half up), floored at minTicks(timer_hz).
// Returns 0 when rpm == 0, slot_count == 0 or timer_hz == 0.
constexpr uint64_t ticksPerSlot(uint32_t rpm, uint16_t slot_count,
                                uint16_t table_degrees, uint32_t timer_hz) noexcept {
  const uint64_t d = 360ULL * (uint64_t)rpm * (uint64_t)slot_count;
  if (d == 0u || timer_hz == 0u) return 0u;
  const uint64_t n = 60ULL * (uint64_t)timer_hz * (uint64_t)table_degrees;
  const uint64_t ticks = (n + d / 2u) / d;
  const uint64_t floor_ticks = minTicks(timer_hz);
  return ticks > floor_ticks ? ticks : floor_ticks;
}

}  // namespace slot_period
