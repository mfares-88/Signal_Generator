// core/app_core/Engine.h - the engine vocabulary of the executor (cycle 16, plan 16 §6.10).
// Plain data and one text function; no platform name. `ports::IPulseEngine` is written in these
// types; the adapter over `IGenerator` (lib/ckp_gen/PulseEngineAdapter.h, G8) converts to and from
// GenError, GenHealth and PatternRef, with a static_assert per enumerator.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace app {

// The ten values of GenError, same order and numbers. Every call of an engine returns the
// reason of that call (never a value read back from a shared word).
enum class EngErr : uint8_t {
  Ok = 0,
  NotInitialized,
  NoTable,
  BadSlotCount,
  BadRpm,
  TimerFail,
  GpioFail,
  BufferOverflow,
  PeriodTooShort,
  WrongCore
};

// What the engine plays: the byte table, its length and the cycle angle (360 or 720).
// The table belongs to the pattern directory; the engine only reads it.
struct EngineTable {
  const uint8_t* slots;
  uint16_t       slot_count;
  uint16_t       degrees;
};

// stall_detect::Event, same order.
enum class HealthEvent : uint8_t { None = 0, Stalled, Persisting, Resumed, Cleared };

// GenHealth: same fields, same order, same types; `event` is a HealthEvent.
struct Health {
  HealthEvent event;
  bool        running;
  bool        stalled;
  bool        recover_tried;
  bool        recover_ok;
  uint32_t    stall_count;
  uint32_t    rpm_rejects;
  uint32_t    rpm;
  uint32_t    age_ms;
  uint32_t    limit_ms;
  uint64_t    period_ticks;
  uint64_t    bound_ticks;
  uint64_t    count0, count1;
  uint16_t    edge;
};

// The ten texts of genErrorString (src/main.cpp at c16-B5), byte for byte. The text of Ok is "".
// Not an enumerator: "Apply: unknown error".
inline const char* engErrText(EngErr e) {
  switch (e) {
    case EngErr::Ok:              return "";
    case EngErr::NotInitialized:  return "Apply: generator not initialized";
    case EngErr::NoTable:         return "Apply: no active pattern table";
    case EngErr::BadSlotCount:    return "Apply: bad slot count";
    case EngErr::BadRpm:          return "Apply: RPM out of range";
    case EngErr::TimerFail:       return "Apply: timer alarm failed";
    case EngErr::GpioFail:        return "Apply: GPIO invalid/reserved";
    case EngErr::BufferOverflow:  return "Apply: pattern too large (>24KB)";
    case EngErr::PeriodTooShort:  return "RPM too high for this pattern";
    case EngErr::WrongCore:       return "Generator called from the wrong core";
  }
  return "Apply: unknown error";
}

}  // namespace app
