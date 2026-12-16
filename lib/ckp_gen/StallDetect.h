// StallDetect.h - task-side stall decision for the table pulse engine (cycle 14).
//
// Header-only, no board or chip symbol; the only include is <stdint.h>. Nothing here runs in
// an ISR. The caller polls from a task and supplies a progress token that changes whenever
// at least one timer alarm was served since the previous poll.
//
//   limit = kSlots * (slot bound in microseconds, rounded up) + kMarginUs
//
// "Slot bound" is the longest slot that can be in flight: the largest period programmed
// since the poll before the one that last saw progress (see Sample::window_max_ticks).
#pragma once
#include <stdint.h>

namespace stall_detect {

constexpr uint32_t kSlots       = 4u;        // slots without an alarm before a stall is declared
constexpr uint32_t kMarginUs    = 500000u;   // fixed allowance on top (0.5 s)
constexpr bool     kAutoRecover = true;      // one logged re-arm per stall; false = report only

enum class Event : uint8_t {
  None = 0,
  Stalled,     // no alarm for longer than the limit (reported once)
  Persisting,  // still no alarm one limit after the re-arm (reported once)
  Resumed,     // alarms seen again after a stall
  Cleared      // stall ended by stop(), apply() or start()
};

struct State {
  uint64_t token = 0;             // token at the poll that last saw progress
  uint64_t bound_ticks = 0;       // slot bound in force since then
  uint32_t since_us = 0;          // clock value at that poll
  bool primed = false;
  bool stalled = false;
  bool recover_spent = false;
  bool persist_reported = false;
};

struct Sample {
  uint32_t now_us;            // wrapping microsecond clock
  uint64_t token;             // progress token
  uint64_t window_max_ticks;  // max(period in force at the previous poll, every period programmed since)
  uint32_t timer_hz;
  bool supervised;            // engine running in the forward direction
  bool rearmed;               // apply() or start() restarted the timer since the previous poll
};

// Limit in microseconds. timer_hz == 0 or a bound above 2^32 - 1 ticks: no limit (never stalls).
constexpr uint64_t limitUs(uint64_t bound_ticks, uint32_t timer_hz) noexcept {
  return (timer_hz == 0u || bound_ticks > 0xFFFFFFFFull)
             ? ~0ull
             : (uint64_t)kSlots * ((bound_ticks * 1000000ull + (timer_hz - 1u)) / timer_hz) + kMarginUs;
}

inline Event step(State& s, const Sample& in) noexcept {
  if (!in.supervised) {
    const Event ev = s.stalled ? Event::Cleared : Event::None;
    s.primed = s.stalled = s.recover_spent = s.persist_reported = false;
    return ev;
  }
  if (!s.primed || in.rearmed) {
    const Event ev = s.stalled ? Event::Cleared : Event::None;
    s.token = in.token; s.since_us = in.now_us; s.bound_ticks = in.window_max_ticks;
    s.primed = true; s.stalled = s.recover_spent = s.persist_reported = false;
    return ev;
  }
  if (in.token != s.token) {
    const Event ev = s.stalled ? Event::Resumed : Event::None;
    s.token = in.token; s.since_us = in.now_us; s.bound_ticks = in.window_max_ticks;
    s.stalled = s.recover_spent = s.persist_reported = false;
    return ev;
  }
  const uint32_t elapsed = in.now_us - s.since_us;   // modulo 2^32
  const bool over = (uint64_t)elapsed > limitUs(s.bound_ticks, in.timer_hz);
  if (!s.stalled) {
    if (over) { s.stalled = true; return Event::Stalled; }
    return Event::None;
  }
  if (s.recover_spent && !s.persist_reported && over) {
    s.persist_reported = true;
    return Event::Persisting;
  }
  return Event::None;
}

// Call after the engine re-armed its timer in answer to Event::Stalled.
inline void noteRecovery(State& s, uint32_t now_us, uint64_t bound_ticks) noexcept {
  s.since_us = now_us; s.bound_ticks = bound_ticks; s.recover_spent = true;
}

}  // namespace stall_detect
