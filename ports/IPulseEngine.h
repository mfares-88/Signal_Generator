// ports/IPulseEngine.h — the pulse engine as the executor sees it (cycle 16, plan 16 §6.10).
// Task context only: no call from an ISR, no virtual call inside the engine's alarm path. The
// types are those of core/app_core/Engine.h. Each of apply, setRpm, start and stop returns the
// reason of that call.
#pragma once
#include <stdint.h>
#include "app_core/Engine.h"

namespace ports {

struct IPulseEngine {
  virtual app::EngErr apply(const app::EngineTable& table, uint32_t rpm) = 0;
  virtual app::EngErr setRpm(uint32_t rpm) = 0;
  virtual app::EngErr start() = 0;
  virtual app::EngErr stop() = 0;
  virtual void        setInvert(uint8_t channel_mask) = 0;
  virtual uint8_t     invert() = 0;
  virtual bool        running() = 0;
  // False: no detector, *out untouched. now_us is the wrapping microsecond clock.
  virtual bool        healthPoll(uint32_t now_us, app::Health* out) = 0;
  virtual uint16_t    edgeCounter() = 0;
  virtual uint32_t    cycleStartUs() = 0;
  virtual uint32_t    cycleDurationUs() = 0;
  // Bench only: stops the timer behind the engine. False: not running or not available.
  virtual bool        debugFreeze() = 0;

 protected:
  ~IPulseEngine() = default;
};

}  // namespace ports
