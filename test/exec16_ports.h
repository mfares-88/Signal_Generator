// test/exec16_ports.h - the executor side of the differential test: port tables over the scripted
// world (world16.h). The engine, clock, pattern, DSL, capture and log tables are the real
// lib/app_exec code (ExecBind, PatternDir, ExecLog) bound to forwards into the scripted world, so
// the diff proves the shipped adapters, not copies of them (plan 16 §20.3, I17). Every other table
// function forwards to the same world function the frozen shims forward to.
#pragma once
#include <stdio.h>
#include <string.h>

#include "app_core/Executor.h"
#include "reference/frozen16/world16.h"

#define DSL_HAS_SIGNAL_CONFIG 1   // as ref16_manager.cpp: the shim headers declare SignalConfig
#include "Dsl.h"
#include "ExecBind.h"
#include "ExecLog.h"
#include "PatternDir.h"
#include "SlotPeriod.h"

namespace exec16 {

// ---- engine and clock: test classes forwarding to the world, bound by the real ExecBind --------
struct WorldEngine : ports::IPulseEngine {
  app::EngErr apply(const app::EngineTable& t, uint32_t rpm) override {
    return (app::EngErr)w16::engApply(t.slots, t.slot_count, t.degrees, rpm);
  }
  app::EngErr setRpm(uint32_t rpm) override { return (app::EngErr)w16::engSetRpm(rpm); }
  app::EngErr start() override { return (app::EngErr)w16::engStart(); }
  app::EngErr stop() override { return (app::EngErr)w16::engStop(); }
  void setInvert(uint8_t m) override { w16::engSetInvert(m); }
  uint8_t invert() override { return w16::engInvert(); }
  bool running() override { return w16::engRunning(); }
  bool healthPoll(uint32_t now_us, app::Health* out) override {
    w16::HealthRaw r{};
    if (!w16::engHealthPoll(now_us, &r)) return false;
    out->event = (app::HealthEvent)r.event;
    out->running = r.running;
    out->stalled = r.stalled;
    out->recover_tried = r.recover_tried;
    out->recover_ok = r.recover_ok;
    out->stall_count = r.stall_count;
    out->rpm_rejects = r.rpm_rejects;
    out->rpm = r.rpm;
    out->age_ms = r.age_ms;
    out->limit_ms = r.limit_ms;
    out->period_ticks = r.period_ticks;
    out->bound_ticks = r.bound_ticks;
    out->count0 = r.count0;
    out->count1 = r.count1;
    out->edge = r.edge;
    return true;
  }
  uint16_t edgeCounter() override { return w16::engEdge(); }
  uint32_t cycleStartUs() override { return w16::engCycleStart(); }
  uint32_t cycleDurationUs() override { return w16::engCycleDur(); }
  bool debugFreeze() override { return w16::engFreeze(); }
};

struct WorldClock : ports::IClock {
  uint32_t nowMs() override { return w16::millisRead(); }
  uint32_t nowUs() override { return w16::microsRead(); }
};

struct WorldLog : ports::ILog {
  void write(const char* bytes, size_t n) override { w16::serialWrite(bytes, n); }
};

// ---- pattern directory hooks over the real DSL compiler and the world's capture ------------------
// The compiler's text of the last failed compile (U16); the lastError hook of the directory.
inline char* lastCompileError() { static char b[sizeof(DslResult::error)]; return b; }
inline bool hCompile(void*, const char* src, PatternRef* out) {
  DslResult r = dslCompile(src);
  *out = r.pattern;
  if (!r.ok) memcpy(lastCompileError(), r.error, sizeof(DslResult::error));
  return r.ok;
}
inline const char* hLastError(void*) { return lastCompileError(); }
inline void hFree(void*, PatternRef* ref) { dslFree(*ref); }
inline bool hCapture(void*, PatternRef* out) { return w16::capFetch(out); }

inline bool dSave(void*, const char* n, const char* s) { return w16::psSave(n, s); }
inline bool dLoad(void*, const char* n, char* dst, uint16_t cap) { return w16::psLoad(n, dst, cap); }
inline bool dRemove(void*, const char* n) { return w16::psDelete(n); }

inline bool capStart(void*, uint16_t revs) { return w16::capStart(13, revs); }   // the shim board's capture_in
inline const char* capLoopback(void*, uint32_t rpm) {
  w16::loopTick(rpm);
  // Same shape as the shipped forward: the text goes through unfiltered, so a non-null empty text
  // reaches the executor, which owns the "nothing to report" test.
  return w16::loopHasError() ? w16::loopMsg() : nullptr;
}

// ---- settings, sweep, owner, UI -----------------------------------------------------------------
inline void sDebounced(void*, uint32_t r) { w16::nvsSetRpmDebounced(r); }
inline bool sInvert(void*, uint8_t m) { return w16::nvsSetInvert(m); }
inline bool sKey(void*, const char* k) { return w16::nvsSetKey(k); }
inline bool sSweep(void*, uint16_t l, uint16_t h, uint8_t m, uint32_t i) { return w16::nvsSetSweep(l, h, m, i); }
inline void sSaveAll(void*, const app::Settings& s) {
  w16::nvsSaveAll(s.pattern_key, s.rpm, s.invert_mask, s.sweep_low_rpm, s.sweep_high_rpm, s.sweep_mode,
                  s.sweep_interval_us);
}
inline void sTick(void*) { w16::nvsTick(); }
inline void wSet(void*, uint16_t l, uint16_t h, uint8_t m, uint32_t i) { w16::wSweepSet(l, h, m, i); }
inline void wBase(void*, uint32_t r) { w16::wSweepBase(r); }

inline void oState(void*, const app::AppState& s) { w16::ownState(s); }
inline void oTable(void*, const app::TableInfo& i, const uint8_t* t) {
  w16::ownTable(t, i.slot_count, i.degrees, i.channel_mask);
}
inline void oRepublish(void*, const app::PatternDesc* active, app::SavedShape* now) {
  // The same calls the G8 forward makes (plan 16 §20.3): list walk by the real fillSavedThunk.
  app::SavedList l;
  app::savedInit(&l);
  app::savedBegin(&l);
  app_exec::SavedFill a = app_exec::savedFillFor(active, now);
  app_exec::fillSavedThunk(&l, &a);
  w16::ownSaved(l);
}
inline void oLoopback(void*, const char* t) { w16::ownLoopback(t); }
inline void oTextFree(void*, const char* t) { w16::textFree(t); }

inline void uRpm(void*, uint32_t r) { w16::uiRpm(r); }
inline void uPattern(void*, uint8_t i) { w16::uiPattern(i); }
inline void uRunning(void*, bool b) { w16::uiRunning(b); }
inline void uInverted(void*, bool b) { w16::uiInverted(b); }
inline void uChannels(void*, uint8_t m, uint8_t i) { w16::uiChannels(m, i); }
inline void uError(void*, const char* t) { w16::uiError(t); }
inline void uSaved(void*) { w16::uiSaved(); }

inline uint32_t gBusy(void*) {   // countBusy200ms of the frozen text, over the virtual clock
  volatile uint32_t n = 0;
  const uint32_t t0 = w16::microsRead();
  while ((uint32_t)w16::microsRead() - t0 < 200000u) n = n + 1u;
  return n;
}
inline uint32_t gHz(void*) { return slot_period::kTimerHz; }
inline int32_t gSchema(void*) { return w16::nvsSchema(); }
inline int32_t gFrom(void*) { return w16::nvsFrom(); }
inline uint32_t gStack(void*) { return w16::stackFree(); }

// The world objects and the directory live in static storage: the registry keeps pointers to the
// directory's key ring (PatternDir.h), and each stream runs in a fresh forked child.
inline app_exec::PatternDir& dir() { static app_exec::PatternDir d; return d; }
inline WorldEngine& engine() { static WorldEngine e; return e; }
inline WorldClock& clock() { static WorldClock c; return c; }
inline WorldLog& sink() { static WorldLog l; return l; }

inline app::ExecPorts makePorts() {
  const app_exec::PatternDirHooks hooks = {nullptr, hCompile, hFree, hCapture, hLastError};
  app_exec::patternDirInit(&dir(), hooks, &clock());
  app::ExecPorts p{};
  p.engine = app_exec::engineOps(&engine());
  p.clock = app_exec::clockOps(&clock());
  p.patterns = app_exec::patternOps();
  p.dsl = {&dir(), app_exec::dirCompile, app_exec::dirDiscard, app_exec::dirAdopt, app_exec::dirDropPrevious,
           dSave, dLoad, dRemove, app_exec::dirLastError, nullptr};
  p.capture = {&dir(), app_exec::dirCaptureStopAndRegister, capStart, capLoopback};
  p.settings = {nullptr, sDebounced, sInvert, sKey, sSweep, sSaveAll, sTick};
  p.sweep = {nullptr, wSet, wBase};
  p.owner = {nullptr, oState, oTable, oRepublish, oLoopback, oTextFree, nullptr};
  p.ui = {nullptr, uRpm, uPattern, uRunning, uInverted, uChannels, uError, uSaved};
  p.log = app_exec::execLogOps(&sink());
  p.diag = {nullptr, gBusy, gHz, gSchema, gFrom, gStack};
  return p;
}

// The executor side of one stream (runs in a forked child).
inline void runExecStream(const w16::Scenario& sc) {
  w16::begin(sc);
  static app::Exec x;
  app::execInit(&x);
  const app::ExecPorts p = makePorts();
  app::Settings loaded{};
  snprintf(loaded.pattern_key, sizeof loaded.pattern_key, "%s", w16::bootKey());
  loaded.rpm = sc.boot_rpm;
  loaded.invert_mask = sc.boot_invert;
  loaded.sweep_low_rpm = sc.boot_low;
  loaded.sweep_high_rpm = sc.boot_high;
  loaded.sweep_mode = sc.boot_mode;
  loaded.sweep_interval_us = sc.boot_interval;
  w16::tr("BOOT");
  app::execLoad(&x, p, loaded);   // the manager's first publishState() (plan 16 §20.4)
  app::execBoot(&x, p, loaded);
  w16::tr("LOOP");
  for (;;) {
    w16::stepBoundary();
    bool got = false;
    app::CallResult* res = nullptr;
    app::Command c{};
    if (!w16::nextStep(&c, &res, &got)) w16::finishChild();
    if (got) {
      app::execCommand(&x, p, c, res);
      w16::ownComplete(res);
    }
    app::execTick(&x, p);
  }
}

}  // namespace exec16
