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

// --- Period carried by the reload value (cycle 14) --------------------------------------
// The counter runs from R up to the fixed alarm count K, then the hardware reloads R:
//   counted span = K - R ticks. The hardware adds kReloadOverheadTicks to every period
//   (measured, rev 2.2), so period = K - R + kReloadOverheadTicks and
//   R = K - (ticks - kReloadOverheadTicks).
// K never changes after begin(). An RPM change writes the reload value only, so it can
// never put an alarm value below the running count.
constexpr uint32_t kMinRpm = 10u;                 // lowest RPM apply() and setRpm() accept
constexpr uint64_t kAlarmTicks = 0x80000000ULL;   // K = 2^31; the high register words stay 0
// Ticks the ESP32-S3 timer adds to each auto-reloaded period at kTimerHz (bench, cycle 14 G9:
// programmed N measured N + 2 at seven periods from 741 to 25000 ticks).
constexpr uint64_t kReloadOverheadTicks = 2u;

// Longest period an accepted request can produce (rpm = kMinRpm, 1 slot, 720 degrees).
constexpr uint64_t maxTicks(uint32_t timer_hz) noexcept {
  return ticksPerSlot(kMinRpm, 1u, 720u, timer_hz);
}

struct AlarmPlan {
  uint64_t alarm_count;   // always kAlarmTicks
  uint64_t reload_count;  // kAlarmTicks - (ticks - kReloadOverheadTicks); 0 when !valid
  bool     valid;         // false: the caller must not touch the timer
};

// ticks is the period wanted on the output. It must be in
// [kReloadOverheadTicks + 1, kAlarmTicks - 1]; anything else gives valid == false.
constexpr AlarmPlan planPeriod(uint64_t ticks) noexcept {
  return (ticks <= kReloadOverheadTicks || ticks >= kAlarmTicks)
             ? AlarmPlan{kAlarmTicks, 0u, false}
             : AlarmPlan{kAlarmTicks, kAlarmTicks - (ticks - kReloadOverheadTicks), true};
}

static_assert(maxTicks(kTimerHz) < kAlarmTicks, "K must exceed the longest slot period");

// --- Shortest period the engine programs (cycle 14, rev 2) ------------------------------
// 18.5 us. Reason: the shortest period with bench soak evidence is 741 ticks at 40 MHz
// (1080 slots / 720 degrees at 6000 RPM). Below it nothing proves that the alarm interrupt
// leaves time for the tasks on its core. Bench row I1 measures the cost of one alarm; the
// rule is cost <= half of this period. ticksPerSlot() still floors at minTicks(); a floored
// value is below this minimum, so it is rejected and never programmed.
constexpr uint64_t kMinPeriodNs = 18500u;

constexpr uint64_t minPeriodTicks(uint32_t timer_hz) noexcept {
  return ((uint64_t)timer_hz * kMinPeriodNs + 999999999u) / 1000000000u;
}

// True when the engine may program this period.
constexpr bool periodAllowed(uint64_t ticks, uint32_t timer_hz) noexcept {
  return timer_hz != 0u && ticks >= minPeriodTicks(timer_hz) && ticks < kAlarmTicks;
}

static_assert(minPeriodTicks(kTimerHz) == 740u, "18.5 us at 40 MHz");
static_assert(periodAllowed(ticksPerSlot(6000u, 1080u, 720u, kTimerHz), kTimerHz),
              "the densest built-in must stay reachable at 6000 RPM");
static_assert(planPeriod(741u).reload_count == kAlarmTicks - 739u, "reload overhead is 2 ticks");
static_assert(kReloadOverheadTicks < minPeriodTicks(kTimerHz), "overhead below the minimum period");

}  // namespace slot_period
