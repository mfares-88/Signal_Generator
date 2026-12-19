// lib/app_exec/ExecBind.cpp - see ExecBind.h. One virtual call per table function.
#include "ExecBind.h"

#include "PatternLibrary.h"

static_assert(app::kSavedMax == PatternLibrary::kUserCapacity, "saved list capacity = user tier capacity");

namespace app_exec {
namespace {

ports::IPulseEngine* E(void* c) { return static_cast<ports::IPulseEngine*>(c); }
ports::IClock*       K(void* c) { return static_cast<ports::IClock*>(c); }

app::EngErr eApply(void* c, const app::EngineTable& t, uint32_t rpm) { return E(c)->apply(t, rpm); }
app::EngErr eSetRpm(void* c, uint32_t rpm) { return E(c)->setRpm(rpm); }
app::EngErr eStart(void* c) { return E(c)->start(); }
app::EngErr eStop(void* c) { return E(c)->stop(); }
void        eSetInvert(void* c, uint8_t m) { E(c)->setInvert(m); }
uint8_t     eInvert(void* c) { return E(c)->invert(); }
bool        eRunning(void* c) { return E(c)->running(); }
bool        eHealth(void* c, uint32_t now_us, app::Health* out) { return E(c)->healthPoll(now_us, out); }
bool        eFreeze(void* c) { return E(c)->debugFreeze(); }
uint16_t    eEdge(void* c) { return E(c)->edgeCounter(); }
uint32_t    eCycleStart(void* c) { return E(c)->cycleStartUs(); }

uint32_t kMs(void* c) { return K(c)->nowMs(); }
uint32_t kUs(void* c) { return K(c)->nowUs(); }

bool pBuiltin(void*, size_t i, app::PatternDesc* out) {
  const PatternRef* p = PatternLibrary::builtinByIndex(i);
  if (!p) return false;
  describe(p, out);
  return true;
}
bool pByKey(void*, const char* key, app::PatternDesc* out) {
  const PatternRef* p = PatternLibrary::findByKey(key);
  if (!p) return false;
  describe(p, out);
  return true;
}

}  // namespace

app::EngineOps engineOps(ports::IPulseEngine* engine) {
  return app::EngineOps{engine, eApply, eSetRpm, eStart, eStop, eSetInvert, eInvert,
                        eRunning, eHealth, eFreeze, eEdge, eCycleStart};
}

app::ClockOps clockOps(ports::IClock* clock) { return app::ClockOps{clock, kMs, kUs}; }

app::PatternOps patternOps() { return app::PatternOps{nullptr, pBuiltin, pByKey}; }

int16_t builtinIndexOf(const PatternRef* p) {
  if (!p) return -1;
  const size_t n = PatternLibrary::builtinCount();
  for (size_t i = 0; i < n; ++i) {
    if (PatternLibrary::builtinByIndex(i) == p) return (int16_t)i;
  }
  return -1;
}

void describe(const PatternRef* p, app::PatternDesc* out) {
  out->handle = p;
  out->key = p->name_key;
  out->table = app::EngineTable{p->table, p->slot_count, p->degrees};
  out->channel_mask = p->channel_mask;
  out->builtin_index = builtinIndexOf(p);
}

void liveFrom(ports::IPulseEngine& engine, uint32_t (*sweep_rpm)(), app::Live* out) {
  out->rpm_now = sweep_rpm();
  out->edge = engine.edgeCounter();
  out->cycle_us = engine.cycleDurationUs();
}

}  // namespace app_exec
