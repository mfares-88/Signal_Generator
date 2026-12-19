// ports/IClock.h — monotonic time (cycle 16, plan 16 §6.10).
#pragma once
#include <stdint.h>
namespace ports {
// Monotonic time. Task context; nowUs() may be called with interrupts masked, so an
// implementation must not block, allocate or log.
struct IClock {
  virtual uint32_t nowMs() = 0;   // wraps after 49.7 days
  virtual uint32_t nowUs() = 0;   // wraps after 71.6 minutes
 protected:
  ~IClock() = default;
};
}  // namespace ports
