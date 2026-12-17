// ports/INetControl.h - the platform's WiFi control (cycle 20, plan 20 §6.2).
// The composition root binds an implementation to app::NetOps. Locking rules (plan 20 §6.2):
// request takes no mutex and never waits; an atomic flag or one short critical section that only
// copies the request.
#pragma once
#include "app_core/Net.h"

namespace ports {
struct INetControl {                       // task-level; never called from an ISR
  virtual bool request(const app::NetRequest& r) = 0;   // never blocks
 protected:
  ~INetControl() = default;
};
}  // namespace ports
