// lib/app_exec/ExecBind.h - the executor's engine, clock and pattern tables over the ports and the
// pattern library (cycle 16, plan 16 §20.2). Plain C++17: no framework, no bus, no UI.
#pragma once
#include <stdint.h>

#include "IClock.h"
#include "IPulseEngine.h"
#include "PatternRef.h"
#include "app_core/AppState.h"
#include "app_core/Executor.h"

namespace app_exec {

// ctx = engine. Each function is one virtual call with the same arguments. engine != nullptr.
app::EngineOps  engineOps(ports::IPulseEngine* engine);
// ctx = clock. clock != nullptr.
app::ClockOps   clockOps(ports::IClock* clock);
// ctx = nullptr. builtin(i): PatternLibrary::builtinByIndex(i); byKey(key): findByKey(key).
// False and *out untouched when the library returns nullptr.
app::PatternOps patternOps();
// Row of a built-in by pointer identity; -1: not a built-in, or nullptr.
int16_t builtinIndexOf(const PatternRef* p);
// handle = p; key = p->name_key; table = {p->table, p->slot_count, p->degrees};
// channel_mask = p->channel_mask; builtin_index = builtinIndexOf(p). p != nullptr.
void describe(const PatternRef* p, app::PatternDesc* out);
// rpm_now = sweep_rpm(); edge = engine.edgeCounter(); cycle_us = engine.cycleDurationUs();
// in this order (the manager's liveFn). sweep_rpm != nullptr.
void liveFrom(ports::IPulseEngine& engine, uint32_t (*sweep_rpm)(), app::Live* out);

}  // namespace app_exec
