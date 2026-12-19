// core/app_core/Executor.cpp - the command executor (cycle 16, plan 16 §6.10, §20.4).
// The manager task and the boot block of src/main.cpp at c16-B5 (test/reference/frozen16/manager.inc,
// boot.inc), statement for statement, behind the function tables of Executor.h. Every outward call
// keeps the order of the manager: engine calls, settings writes, state commits, UI notifications and
// log lines. Proof: test_app_executor (rows) and test_app_executor_diff (seeded streams).
// Plain C++17, no platform name, no static or global state: the state is the caller's Exec.
#include "app_core/Executor.h"
#include "app_core/NetExec.h"

#include <string.h>

namespace app {
namespace {

const char* const kStallText = "Output stalled - see serial";
constexpr uint8_t kSweepOff = 0;   // SWEEP_OFF

// Appends text to dst at *n, keeping a NUL inside cap: what snprintf(dst, cap, "%s%s%s", ...) stores.
void appendBounded(char* dst, size_t* n, size_t cap, const char* text) {
  const size_t room = cap - 1 - *n;
  const size_t len = strlen(text);
  const size_t take = len < room ? len : room;
  memcpy(dst + *n, text, take);
  *n += take;
  dst[*n] = '\0';
}

// A refusal that apply() makes before it touches the timer or the table: the engine is left as it was.
bool isPreCommitRefusal(EngErr e) {
  switch (e) {
    case EngErr::NotInitialized:
    case EngErr::NoTable:
    case EngErr::BadSlotCount:
    case EngErr::BadRpm:
    case EngErr::BufferOverflow:
    case EngErr::PeriodTooShort:
    case EngErr::WrongCore:
      return true;
    case EngErr::Ok:
    case EngErr::TimerFail:
    case EngErr::GpioFail:
      return false;
  }
  return false;
}

const char* applyFailText(EngErr e) {
  const char* t = engErrText(e);
  return (t && t[0]) ? t : "Pattern apply failed";
}

struct Run {
  Exec& x;
  const ExecPorts& p;

  // ---- log ---------------------------------------------------------------------------------
  void log(LogId id, const LogArgs& a) const { p.log.line(p.log.ctx, id, a); }
  void logText(LogId id, const char* text) const {
    LogArgs a{};
    a.text = text;
    log(id, a);
  }

  // ---- UI ----------------------------------------------------------------------------------
  void uiError(const char* t) const { p.ui.error(p.ui.ctx, t); }
  void uiSaved() const { p.ui.saved(p.ui.ctx); }
  // The UI has one error text: a success must not erase the stall text while a stall is active.
  void uiClearError() const { uiError(x.stall_active ? kStallText : ""); }

  // ---- state commit ------------------------------------------------------------------------
  // The manager's fillStateFn: the same assignments; the owner overwrites generation, drop_count
  // and notes_generation.
  void publishState() const {
    AppState s;
    stateInit(&s);
    s.base_rpm = x.settings.rpm;
    s.sweep_interval_us = x.settings.sweep_interval_us;
    s.stall_count = x.stall_count;
    s.sweep_low_rpm = x.settings.sweep_low_rpm;
    s.sweep_high_rpm = x.settings.sweep_high_rpm;
    s.sweep_mode = x.settings.sweep_mode;
    s.running = x.running ? 1 : 0;
    s.inverted = x.inverted ? 1 : 0;
    s.invert_mask = x.settings.invert_mask;
    if (x.has_active) {
      stateSetPattern(&s, x.active.key, x.active.table.degrees, x.active.channel_mask);
    } else {
      stateClearPattern(&s);
    }
    p.owner.commitState(p.owner.ctx, s);
  }

  // True when the entry count or the active row changed with this publish.
  bool publishSaved() const {
    SavedShape now = {0, -1};
    p.owner.republishSaved(p.owner.ctx, x.has_active ? &x.active : nullptr, &now);
    const bool changed = (now.count != x.saved_shape.count) || (now.active != x.saved_shape.active);
    x.saved_shape = now;
    return changed;
  }

  // The table record, the state and the saved list, in that order (plan 16 I8, I9).
  bool publishActive() const {
    if (x.has_active) {
      const TableInfo ti = {0, x.active.table.slot_count, x.active.table.degrees, x.active.channel_mask, 1};
      p.owner.setActiveTable(p.owner.ctx, ti, x.active.table.slots);
    } else {
      const TableInfo ti = {0, 0, 0, 0, 0};
      p.owner.setActiveTable(p.owner.ctx, ti, nullptr);
    }
    publishState();
    return publishSaved();
  }

  // ---- fault stop --------------------------------------------------------------------------
  // A successful Start or Stop: the operator has acted on a fault stop, so its kept text is released.
  void clearFaultStop() const {
    if (x.fault_stop) {
      x.fault_stop = false;
      x.stall_active = false;
    }
  }

  // ---- apply -------------------------------------------------------------------------------
  // The only caller of the engine apply. A failed apply can fail-stop the engine; only when this
  // call turned a running engine into a stopped one are the running flag and the UI brought in line.
  bool applyChecked(const PatternDesc& ref, uint32_t rpm, EngErr* err = nullptr) const {
    const bool was = p.engine.running(p.engine.ctx);
    const EngErr e = p.engine.apply(p.engine.ctx, ref.table, rpm);
    if (e == EngErr::Ok) return true;
    if (err) *err = e;
    logText(LogId::ApplyFailed, engErrText(e));
    if (was && !p.engine.running(p.engine.ctx)) {
      x.running = false;
      publishState();
      x.fault_stop = true;
      p.ui.running(p.ui.ctx, false);
      log(LogId::OutputStopped, LogArgs{});
    }
    return false;
  }

  // Returns the identity of the pattern that is active after the call (the manager returned that
  // pointer; callers compare it with the requested one): ref's on success, else the earlier active
  // pattern's, nullptr when none.
  const void* applyPatternRef(const PatternDesc& ref, uint32_t rpm, EngErr* err) const {
    *err = EngErr::Ok;
    if (applyChecked(ref, rpm, err)) {
      x.active = ref;
      x.has_active = true;
      const bool saved_changed = publishActive();
      p.ui.channels(p.ui.ctx, ref.channel_mask, p.engine.invert(p.engine.ctx));
      if (saved_changed) uiSaved();
      return ref.handle;
    }
    // Rollback to the last good pattern. Skipped when the refused apply left the engine running the
    // old pattern untouched: re-applying it would only restart it at edge 0.
    if (x.has_active && !(p.engine.running(p.engine.ctx) && isPreCommitRefusal(*err))) {
      (void)applyChecked(x.active, rpm);
    }
    return x.has_active ? x.active.handle : nullptr;
  }

  void storeKey(const char* key) const {
    strncpy(x.settings.pattern_key, key, sizeof(x.settings.pattern_key) - 1);
    x.settings.pattern_key[sizeof(x.settings.pattern_key) - 1] = '\0';
  }

  // SelectNamed and SelectSaved: one path. `key` is not null.
  void selectByKey(const char* key) const {
    PatternDesc d{};
    if (!p.patterns.byKey(p.patterns.ctx, key, &d)) {
      uiError("Unknown pattern key");
      return;
    }
    EngErr err = EngErr::Ok;
    const void* applied = applyPatternRef(d, x.cfg_rpm, &err);
    if (applied == d.handle) {
      if (d.key) {
        storeKey(d.key);
        (void)p.settings.setPatternKey(p.settings.ctx, d.key);
      }
      // A user pattern has its row in the SAVED category: the UI resyncs the saved list.
      if (d.builtin_index >= 0) {
        x.pattern_idx = (uint8_t)d.builtin_index;
        p.ui.pattern(p.ui.ctx, x.pattern_idx);
      } else {
        uiSaved();
      }
      uiClearError();
    } else {
      if (d.builtin_index >= 0) {
        p.ui.pattern(p.ui.ctx, x.pattern_idx);
      } else {
        uiSaved();
      }
      uiError(applyFailText(err));
      logText(LogId::NamedApplyFailed, applyFailText(err));
    }
  }

  // ---- commands ----------------------------------------------------------------------------
  void setRpm(int32_t val) const {
    const uint32_t requested = (uint32_t)val;
    const uint32_t clamped = requested < 100u ? 100u : (requested > 6000u ? 6000u : requested);
    const EngErr err = p.engine.setRpm(p.engine.ctx, clamped);
    if (err == EngErr::Ok) {
      x.cfg_rpm = clamped;
      x.settings.rpm = clamped;
      publishState();
      p.sweep.setBaseRpm(p.sweep.ctx, clamped);
      p.settings.setRpmDebounced(p.settings.ctx, clamped);
      uiClearError();
      if (clamped != requested) p.ui.rpm(p.ui.ctx, clamped);
    } else {
      p.ui.rpm(p.ui.ctx, x.cfg_rpm);
      if (err == EngErr::PeriodTooShort) {
        uiError(engErrText(err));
        LogArgs a{};
        a.u0 = clamped;
        a.text = engErrText(err);
        log(LogId::SetRpmRejected, a);
      } else {
        uiError("Invalid RPM");
      }
    }
  }

  void start() const {
    const EngErr err = p.engine.start(p.engine.ctx);
    if (err == EngErr::Ok) {
      x.running = true;
      publishState();
      p.ui.running(p.ui.ctx, true);
      clearFaultStop();
      uiClearError();
    } else {
      uiError(engErrText(err));
      logText(LogId::StartRejected, engErrText(err));
    }
  }

  void stop() const {
    const EngErr err = p.engine.stop(p.engine.ctx);
    if (err == EngErr::Ok) {
      x.running = false;
      publishState();
      p.ui.running(p.ui.ctx, false);
      clearFaultStop();
      uiError("");
    } else {
      uiError(engErrText(err));
      logText(LogId::StopRejected, engErrText(err));
    }
  }

  void setInvert(int32_t val) const {
    const bool requested = (val != 0);
    p.engine.setInvert(p.engine.ctx, requested ? 0x01u : 0x00u);
    x.inverted = ((p.engine.invert(p.engine.ctx) & 0x01u) != 0);
    x.settings.invert_mask = p.engine.invert(p.engine.ctx);
    publishState();
    (void)p.settings.setInvertMask(p.settings.ctx, x.settings.invert_mask);
    p.ui.inverted(p.ui.ctx, x.inverted);
    uiClearError();
  }

  void selectBuiltin(int32_t val) const {
    const size_t idx = (size_t)(uint32_t)val;
    PatternDesc d{};
    if (!p.patterns.builtin(p.patterns.ctx, idx, &d)) {
      uiError("Bad builtin index");
      return;
    }
    EngErr err = EngErr::Ok;
    const void* applied = applyPatternRef(d, x.cfg_rpm, &err);
    if (applied == d.handle) {
      x.pattern_idx = (uint8_t)idx;
      if (d.key) {
        storeKey(d.key);
        (void)p.settings.setPatternKey(p.settings.ctx, d.key);
      }
      uiClearError();
      p.ui.pattern(p.ui.ctx, x.pattern_idx);
    } else {
      p.ui.pattern(p.ui.ctx, x.pattern_idx);
      uiError(applyFailText(err));
      logText(LogId::PatternApplyFailed, applyFailText(err));
    }
  }

  enum class Load { Applied, CompileFailed, Refused, NotAdopted };

  // LoadDsl: compile, apply, adopt, publish, drop the replaced table (I8), tell the UI, free the source.
  // A compile that fails shows the compiler's text first (U16). `err` receives the engine's refusal.
  Load loadDslBody(const char* src, EngErr* err) const {
    Load how = Load::CompileFailed;
    PatternDesc cand{};
    if (p.dsl.compile(p.dsl.ctx, src, &cand)) {
      if (applyChecked(cand, x.cfg_rpm, err)) {
        PatternDesc reg{};
        p.dsl.adopt(p.dsl.ctx, &reg);
        if (reg.handle) {
          x.active = reg;
          x.has_active = true;
          how = Load::Applied;
        } else {   // the user tier is full: no active pattern (plan 16 §20.2)
          x.has_active = false;
          x.active = PatternDesc{};
          how = Load::NotAdopted;
        }
        (void)publishActive();
        p.dsl.dropPrevious(p.dsl.ctx);
        uiSaved();
        uiClearError();
      } else {
        p.dsl.discard(p.dsl.ctx);
        how = Load::Refused;
      }
    } else {
      const char* t = p.dsl.lastError ? p.dsl.lastError(p.dsl.ctx) : nullptr;
      uiError((t && t[0]) ? t : "DSL compile error");
    }
    p.owner.textFree(p.owner.ctx, src);
    return how;
  }

  void loadDsl(const char* src) const {
    if (!src) return;
    EngErr err = EngErr::Ok;
    (void)loadDslBody(src, &err);
  }

  // LoadStored: read the named stored source into an owned buffer, run the LoadDsl body on it, mark
  // the directory on success, free the name.
  void loadStored(const char* name) const {
    if (!name) return;
    char* buf = p.owner.textAlloc ? p.owner.textAlloc(p.owner.ctx, kDslSourceCap) : nullptr;
    if (!buf) {
      uiError("Out of memory");
    } else if (!p.dsl.load(p.dsl.ctx, name, buf, (uint16_t)kDslSourceCap)) {
      uiError("No such pattern");
      p.owner.textFree(p.owner.ctx, buf);
    } else {
      EngErr err = EngErr::Ok;
      const Load how = loadDslBody(buf, &err);
      if (how == Load::Applied) {
        if (p.dsl.markStored) p.dsl.markStored(p.dsl.ctx, name);
      } else if (how == Load::Refused) {
        uiError(applyFailText(err));
      }
    }
    p.owner.textFree(p.owner.ctx, name);
  }

  void setSweep(const SweepArgs& s) const {
    p.sweep.set(p.sweep.ctx, s.low_rpm, s.high_rpm, s.mode, s.interval_us);
    x.settings.sweep_low_rpm = s.low_rpm;
    x.settings.sweep_high_rpm = s.high_rpm;
    x.settings.sweep_mode = s.mode;
    x.settings.sweep_interval_us = s.interval_us;
    publishState();
    (void)p.settings.setSweep(p.settings.ctx, s.low_rpm, s.high_rpm, s.mode, s.interval_us);
    uiClearError();
  }

  void captureStart(int32_t val) const {
    const uint16_t revs = (uint16_t)((uint32_t)val ? (uint32_t)val : 2u);
    if (!p.capture.start(p.capture.ctx, revs)) {
      uiError("Capture start failed");
    } else {
      uiClearError();
    }
  }

  void captureStop() const {
    if (p.capture.stopAndRegister(p.capture.ctx)) {
      // Republished whether or not the registration succeeded: a fifth capture rewrites a ring key
      // in place and keeps the count (F8), so the UI is told either way.
      (void)publishSaved();
      uiSaved();
      uiClearError();
    } else {
      if (publishSaved()) uiSaved();
      uiError("No capture data");
    }
  }

  void saveUser(const SaveArgs& s) const {
    const char* name = s.name;
    const char* dsl = s.src;
    if (!name) {
      if (dsl) p.owner.textFree(p.owner.ctx, dsl);
      return;
    }
    if (dsl && dsl[0] != '\0') {
      if (!p.dsl.save(p.dsl.ctx, name, dsl)) {
        uiError("Save failed");
      } else {
        uiClearError();
      }
    } else if (x.has_active) {
      // Fallback (serial CLI, no source on hand): a placeholder that references the active key.
      char placeholder[96];
      size_t n = 0;
      appendBounded(placeholder, &n, sizeof(placeholder), "// saved alias of ");
      appendBounded(placeholder, &n, sizeof(placeholder), x.active.key ? x.active.key : "(active)");
      appendBounded(placeholder, &n, sizeof(placeholder), "\n");
      (void)p.dsl.save(p.dsl.ctx, name, placeholder);
    }
    p.owner.textFree(p.owner.ctx, name);
    if (dsl) p.owner.textFree(p.owner.ctx, dsl);
  }

  void debugStall() const {
    if (p.engine.debugFreeze(p.engine.ctx)) {
      log(LogId::StallTestDone, LogArgs{});
    } else {
      log(LogId::StallTestNotDone, LogArgs{});
    }
  }

  // Progress token as the stall detector forms it: changes whenever at least one alarm was served.
  uint64_t progressToken() const {
    const uint64_t start = p.engine.cycleStartUs(p.engine.ctx);
    const uint64_t edge = p.engine.edgeCounter(p.engine.ctx);
    return (start << 16) | edge;
  }

  // ISRCOST: the share of busy-loop iterations lost while the output runs, times the slot period.
  void runIsrCost() const {
    if (!p.engine.running(p.engine.ctx) || x.settings.sweep_mode != kSweepOff) {
      log(LogId::IsrCostNeedsRunning, LogArgs{});
      return;
    }
    if (x.health.stalled) {
      log(LogId::IsrCostStalled, LogArgs{});
      return;
    }
    const uint64_t period_ticks = x.health.period_ticks;
    const uint64_t tok0 = progressToken();
    const uint32_t n_run = p.diag.busyCount200ms(p.diag.ctx);
    if (progressToken() == tok0) {
      log(LogId::IsrCostNoAlarm, LogArgs{});
      return;
    }
    (void)p.engine.stop(p.engine.ctx);
    const uint32_t n_stop = p.diag.busyCount200ms(p.diag.ctx);
    (void)p.engine.start(p.engine.ctx);
    uint64_t cost_ns = 0;
    uint32_t load_pct = 0;
    if (n_stop > n_run) {
      const uint64_t lost = (uint64_t)(n_stop - n_run);
      cost_ns = lost * period_ticks * (1000000000ull / p.diag.timerHz(p.diag.ctx)) / n_stop;
      load_pct = (uint32_t)(lost * 100u / n_stop);
    }
    LogArgs a{};
    a.q0 = period_ticks;
    a.u0 = n_run;
    a.u1 = n_stop;
    a.q1 = cost_ns;
    a.u2 = load_pct;
    log(LogId::IsrCost, a);
  }

  void readUserDsl(const ReadArgs& r, CallResult* result) const {
    const bool found = r.dst != nullptr && p.dsl.load(p.dsl.ctx, r.name, r.dst, r.cap);
    if (result) {
      result->status = found ? CallStatus::Ok : CallStatus::NotFound;
      result->text = nullptr;
    }
  }

  void deleteUser(const char* name, CallResult* result) const {
    const bool removed = p.dsl.remove(p.dsl.ctx, name);
    if (result) {
      result->status = removed ? CallStatus::Ok : CallStatus::NotFound;
      result->text = nullptr;
    }
  }

  void saveSettings(CallResult* result) const {
    p.settings.saveAll(p.settings.ctx, x.settings);
    if (result) {
      result->status = CallStatus::Ok;
      result->text = nullptr;
    }
  }

  // ---- tick --------------------------------------------------------------------------------
  // Reports one detector event: log line, UI error slot, stall flag.
  void reportHealthEvent() const {
    const Health& h = x.health;
    switch (h.event) {
      case HealthEvent::Stalled: {
        const char* action = !h.recover_tried ? "none" : (h.recover_ok ? "rearm:ok" : "rearm:failed");
        LogArgs a{};
        a.health = &h;
        a.text = action;
        log(LogId::Stall, a);
        x.stall_active = true;
        uiError(kStallText);
        break;
      }
      case HealthEvent::Persisting: {
        LogArgs a{};
        a.health = &h;
        log(LogId::StallPersist, a);
        x.stall_active = true;
        uiError(kStallText);
        break;
      }
      case HealthEvent::Resumed:
      case HealthEvent::Cleared: {
        // A stall ended by a fail-stop is a fault, not an operator stop: cause=fault, and the stall
        // text stays until the operator starts or stops.
        const bool fault = (h.event == HealthEvent::Cleared) && !h.running && x.fault_stop;
        const char* cause = (h.event == HealthEvent::Resumed) ? "edges" : (h.running ? "rearm" : (fault ? "fault" : "stop"));
        LogArgs a{};
        a.u0 = h.stall_count;
        a.text = cause;
        log(LogId::StallEnd, a);
        if (!fault) {
          x.stall_active = false;
          uiError("");
        }
        break;
      }
      case HealthEvent::None:
        break;
    }
  }

  void printStat() const {
    const char* pat = (x.has_active && x.active.key && x.active.key[0]) ? x.active.key : "-";
    LogArgs a{};
    a.health = &x.health;
    a.flag = p.engine.running(p.engine.ctx);
    a.u0 = x.settings.rpm;
    a.text = pat;
    a.u1 = p.engine.invert(p.engine.ctx);
    a.u2 = x.settings.sweep_mode;
    a.i0 = p.diag.storedSchema(p.diag.ctx);
    a.i1 = p.diag.migratedFrom(p.diag.ctx);
    a.u3 = p.diag.stackFree(p.diag.ctx);
    log(LogId::Stat, a);
  }

  void tick() const {
    // Stall detector: one poll every pass. The engine re-arms once per stall; this reports.
    if (p.engine.healthPoll(p.engine.ctx, p.clock.nowUs(p.clock.ctx), &x.health)) {
      const Health& h = x.health;
      const bool stall_count_changed = (x.stall_count != h.stall_count);
      x.stall_count = h.stall_count;
      // x.running still true here means no operator STOP did it, so it is a fault stop. Latched
      // before the event is reported, so a Cleared in this same poll already reads it.
      const bool fault_stopped = x.running && !h.running;
      if (fault_stopped) x.fault_stop = true;
      reportHealthEvent();
      if (fault_stopped) x.running = false;
      if (fault_stopped || stall_count_changed) publishState();
      if (fault_stopped) {
        p.ui.running(p.ui.ctx, false);
        log(LogId::OutputStopped, LogArgs{});
      }
      // Period refusals: at most one line per second.
      if (h.rpm_rejects != x.rej_reported) {
        const uint32_t now_ms = p.clock.nowMs(p.clock.ctx);
        if (!x.rej_ever_reported || now_ms - x.rej_last_ms >= 1000u) {
          LogArgs a{};
          a.health = &h;
          log(LogId::RpmLimit, a);
          x.rej_reported = h.rpm_rejects;
          x.rej_last_ms = now_ms;
          x.rej_ever_reported = true;
        }
      }
    }
    if (x.stat_pending) {
      printStat();
      x.stat_pending = false;
    }
    p.settings.tick(p.settings.ctx);
    // Loopback validator: a sticky diagnostic goes to the notes.
    const char* msg = p.capture.loopbackPoll(p.capture.ctx, x.settings.rpm);
    if (msg && *msg) p.owner.setLoopbackError(p.owner.ctx, msg);
  }

  // ---- boot --------------------------------------------------------------------------------
  void boot(const Settings& loaded) const {
    x.settings = loaded;
    // Restore the last applied pattern: an unknown key or a failed lookup falls back to built-in 0.
    x.cfg_rpm = x.settings.rpm;
    PatternDesc d{};
    bool have = false;
    if (x.settings.pattern_key[0] != '\0') {
      have = p.patterns.byKey(p.patterns.ctx, x.settings.pattern_key, &d);
    }
    if (!have) {
      have = p.patterns.builtin(p.patterns.ctx, 0, &d);
    }
    if (have && applyChecked(d, x.cfg_rpm)) {
      x.active = d;
      x.has_active = true;
      if (d.key) storeKey(d.key);
      if (d.builtin_index >= 0) x.pattern_idx = (uint8_t)d.builtin_index;
      if (publishActive()) uiSaved();
    } else {
      // The saved list is published once at boot either way.
      if (publishSaved()) uiSaved();
      uiError("Restore pattern failed");
    }
    // Restore the sweep.
    p.sweep.set(p.sweep.ctx, x.settings.sweep_low_rpm, x.settings.sweep_high_rpm, x.settings.sweep_mode,
                x.settings.sweep_interval_us);
    // Restore the invert mask and start.
    p.engine.setInvert(p.engine.ctx, x.settings.invert_mask);
    x.inverted = ((x.settings.invert_mask & 0x01u) != 0);
    const EngErr start_err = p.engine.start(p.engine.ctx);
    x.running = p.engine.running(p.engine.ctx);   // the engine's own flag, not the call result
    if (start_err != EngErr::Ok) logText(LogId::BootStartFailed, engErrText(start_err));
    publishState();   // the last commit of setup()
  }
};

}  // namespace

void execInit(Exec* x) {
  memset(x, 0, sizeof(*x));
  x->cfg_rpm = 1000;
  x->saved_shape = SavedShape{0, -1};
  linkInit(&x->net.link);
}

namespace {
const char kPlayTag = 0;   // the identity (PatternDesc::handle) of a PlayTable pattern: no directory entry has it
}

EngErr execPlayTable(Exec* x, const ExecPorts& p, const PlayTable& t) {
  const Run r{*x, p};
  const PatternDesc d{&kPlayTag, t.key, EngineTable{t.slots, t.slot_count, t.degrees}, t.channel_mask, -1};
  EngErr err = EngErr::Ok;
  (void)r.applyPatternRef(d, x->cfg_rpm, &err);
  if (err != EngErr::Ok) return err;
  r.uiClearError();
  return EngErr::Ok;
}

bool execProfileActive(const Exec* x) { return x->has_active && x->active.handle == &kPlayTag; }

void execLoad(Exec* x, const ExecPorts& p, const Settings& loaded) {
  x->settings = loaded;
  Run{*x, p}.publishState();
}

void execBoot(Exec* x, const ExecPorts& p, const Settings& loaded) { Run{*x, p}.boot(loaded); }

void execTick(Exec* x, const ExecPorts& p) {
  Run{*x, p}.tick();
  netExecTick(&x->net, p);
}

namespace {
// cycle 20: a profile call. Without ProfileOps (the firmware today) every one answers Unsupported.
void profileCall(const ExecPorts& p, const Command& c, CallResult* result) {
  ProfileCall* call = c.u.prof;
  CallStatus st = CallStatus::Ok;
  if (!call) {
    st = CallStatus::Undelivered;
  } else if (!p.profile.exec) {
    call->err = ProfErr::Unsupported;
    st = CallStatus::Unsupported;
  } else {
    p.profile.exec(p.profile.ctx, c.type, call);
  }
  if (result) { result->status = st; result->text = nullptr; }
}
}  // namespace

void execCommand(Exec* x, const ExecPorts& p, const Command& c, CallResult* result) {
  const Run r{*x, p};
  switch (c.type) {
    case CmdType::SetRpm:        r.setRpm(c.u.val); break;
    case CmdType::Start:         r.start(); break;
    case CmdType::Stop:          r.stop(); break;
    case CmdType::SetInvert:     r.setInvert(c.u.val); break;
    case CmdType::SelectBuiltin: r.selectBuiltin(c.u.val); break;
    case CmdType::SelectNamed:
      // The key is not owned (Command.h); it is never freed here.
      if (c.u.key) r.selectByKey(c.u.key);
      break;
    case CmdType::SelectSaved:
      // The SelectNamed path with a key the command owns: freed on every path, also when null.
      if (c.u.text) r.selectByKey(c.u.text);
      p.owner.textFree(p.owner.ctx, c.u.text);
      break;
    case CmdType::LoadDsl:       r.loadDsl(c.u.text); break;
    case CmdType::LoadStored:    r.loadStored(c.u.text); break;
    case CmdType::SetSweep:      r.setSweep(c.u.sweep); break;
    case CmdType::CaptureStart:  r.captureStart(c.u.val); break;
    case CmdType::CaptureStop:   r.captureStop(); break;
    case CmdType::SaveUser:      r.saveUser(c.u.save); break;
    case CmdType::Status:
      // Printed after this pass's health poll, so the line shows the engine after every earlier command.
      x->stat_pending = true;
      break;
    case CmdType::DebugStall:    r.debugStall(); break;
    case CmdType::DebugIsrCost:  r.runIsrCost(); break;
    case CmdType::SaveSettings:  r.saveSettings(result); break;
    case CmdType::ReadUserDsl:   r.readUserDsl(c.u.read, result); break;
    case CmdType::DeleteUser:    r.deleteUser(c.u.name, result); break;
    case CmdType::NetJoin:
    case CmdType::NetForget:
    case CmdType::NetApPassNew:
    case CmdType::NetApPassSet:
    case CmdType::NetScan:
    case CmdType::LinkReport:
    case CmdType::NetScanReport:
    case CmdType::NetRetry:
      netExecCommand(&x->net, p, c);
      break;
    case CmdType::ProfilePut:
    case CmdType::ProfileGet:
    case CmdType::ProfileDelete:
    case CmdType::ProfileApply:
    case CmdType::PhaseSet:
      profileCall(p, c, result);
      break;
  }
}

}  // namespace app
