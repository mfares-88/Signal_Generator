static const char* genErrorString(GenError e) {
  switch (e) {
    case GenError::OK:                return "";
    case GenError::NOT_INITIALIZED:   return "Apply: generator not initialized";
    case GenError::NO_TABLE:          return "Apply: no active pattern table";
    case GenError::BAD_SLOT_COUNT:    return "Apply: bad slot count";
    case GenError::BAD_RPM:           return "Apply: RPM out of range";
    case GenError::TIMER_FAIL:        return "Apply: timer alarm failed";
    case GenError::GPIO_FAIL:         return "Apply: GPIO invalid/reserved";
    case GenError::BUFFER_OVERFLOW:   return "Apply: pattern too large (>24KB)";
    case GenError::PERIOD_TOO_SHORT:  return "RPM too high for this pattern";
    case GenError::WRONG_CORE:        return "Generator called from the wrong core";
  }
  return "Apply: unknown error";
}

// -------------------- Debug -------------------
#define DEBUG 1
#if DEBUG
  #define DBG_BEGIN()     Serial.begin(921600)
  #define DBG_PRINTLN(x)  Serial.println(x)
  #define DBG_PRINTF(...) Serial.printf(__VA_ARGS__)
#else
  #define DBG_BEGIN()
  #define DBG_PRINTLN(x)
  #define DBG_PRINTF(...)
#endif

// =====================================================
// Control / Manager (Core 1)
// =====================================================

// Commands arrive as app_bus_owner::Item (app::Command plus, for a synchronous
// call, its result slot) on the bus queue created by app_bus_owner::begin().
// The drop counter of failed counted enqueues lives in src/app_bus.cpp.

// ---- Backend selection -------------------------------------------------
//
// M1.3: the native byte-table backend drives the manager↔generator path.
static TableCkpGenerator gGenInstance;
static IGenerator& gGen = gGenInstance;
// The generator's log sink (cycle 15, D13): installed in setup() before gGen.begin().
static SerialLog gGenLog;

static EdgePulseCapture  capRX;

// gCfg / gPatternIdx: gPatternIdx shadows the active builtin index for UI
// sync purposes; gCfg.rpm still represents the operator's "base RPM" target
// (sweep task rides on top).
//
// s_settings (cycle 15, plan 15 D9): the manager's live persisted record.
// Filled by NvsStore::loadAll() in setup(); every write of the RPM, pattern
// key, invert mask or sweep settings writes the same field here, so a serial
// `s` (SaveSettings) saves current values. Written by the manager task and by
// setup(). setup() writes it without a lock after managerTask exists (pattern
// key, from the boot restore), while the manager may already read it
// (publishState, captureLoopbackTick); it does so before any reader task starts
// (serialCliBegin / wifiLinkInit) and re-commits with publishState() at the end
// of setup().
static NvsStore::Settings s_settings{};
static_assert(sizeof(NvsStore::Settings::pattern_key) == app::kKeyBufLen, "Settings key size");
static SignalConfig gCfg{1000, 60, 1, 2, GAP_AT_END, false};
static uint8_t gPatternIdx = 0;
// Cycle 14 (rev 2): starts false and is set from gGen.isRunning() after the
// boot start(). Two writers, not one: managerTask is created before the boot
// apply() and start(), so it can write gRunning (Start/Stop commands, a
// failed apply, the stall poll) while setup() is still running. setup()
// writes it in applyChecked() (only when its apply stops a running engine)
// and last from gGen.isRunning(), the engine's own flag. Each write is a single
// byte, so a reader never sees a torn value. After setup() returns only the
// manager task writes it.
static volatile bool gRunning = false;
static volatile bool gInverted = false;
static const PatternRef* gActivePattern = nullptr;

// ---- DSL scratch table (cycle 16, plan 16 D9) ---------------------------
//
// The manager owns the single "scratch_dsl" PSRAM table produced by a LoadDsl
// command. It stays registered and alive until the next successful LoadDsl
// replaces it, also while another pattern plays, so `SELECT scratch_dsl`
// always reaches a live table. The replacing LoadDsl publishes the new table
// (publishActive) and only then frees the old one (plan 16 I8). Manager task
// only. At most one table (<= 4,096 B of PSRAM) is held.
static PatternRef s_scratch_dsl{};   // valid iff .table != nullptr

// The UI submits its own Commands since cycle 16 (plan 16 D3: lib/ui_lvgl/ui_shell.cpp).

// --- Backend application helpers -------------------------------------------

// Error slot (cycle 14, rev 2, I10). The UI has one error text. A success
// elsewhere must not erase the stall text while a stall is active, so the
// success paths call this instead of ui_show_error("").
// s_stall_active is set and cleared by the stall handling of the manager
// task (cycle 14, G6). Manager task only.
static bool s_stall_active = false;
static const char* const kStallText = "Output stalled - see serial";
static void uiClearError() {
  ui_show_error(s_stall_active ? kStallText : "");
}

// Fault stop (cycle 14, G8 fix round). Set when the engine went from running
// to stopped without an operator STOP: a failed re-arm, a failed START re-arm
// or a failed apply restart, all of which end in the engine's fail-stop. The
// stall that such a stop ends is then reported as "STALL-END cause=fault"
// and its UI text is kept. A successful START or STOP (the operator acts)
// clears it. Written by the manager task; setup()'s applyChecked() can set it
// only if the engine already runs during boot (a START queued before the
// boot apply). A single byte, read by the manager task only.
static bool s_fault_stop = false;

// Called on a successful Start or Stop command: the operator has acted on a
// fault stop, so its kept stall text is released.
static void clearFaultStop() {
  if (s_fault_stop) {
    s_fault_stop = false;
    s_stall_active = false;
  }
}

// Stalls since boot, mirrored by the manager task from GenHealth and
// committed to AppState.stall_count for the WiFi tel frame (I10, D13).
static volatile uint32_t s_stall_count = 0;

// ---- AppState commit (cycle 15, plan 15 §6.6) -----------------------------
// The working variables of this file (gRunning, gInverted, gActivePattern,
// s_settings, s_stall_count) stay the manager's own. After each write that
// another task may read, the writer commits them to the bus with
// publishState(), before the next command is taken and before a synchronous
// call is completed. Manager task, and setup() before serialCliBegin().
static void fillStateFn(app::AppState* s, void*) {
  s->base_rpm          = s_settings.rpm;
  s->sweep_interval_us = s_settings.sweep_interval_us;
  s->stall_count       = s_stall_count;
  s->sweep_low_rpm     = s_settings.sweep_low_rpm;
  s->sweep_high_rpm    = s_settings.sweep_high_rpm;
  s->sweep_mode        = s_settings.sweep_mode;
  s->running           = gRunning ? 1 : 0;
  s->inverted          = gInverted ? 1 : 0;
  s->invert_mask       = s_settings.invert_mask;
  const PatternRef* p = gActivePattern;
  if (p) {
    app::stateSetPattern(s, p->name_key, p->degrees, p->channel_mask);
  } else {
    app::stateClearPattern(s);
  }
}
static void publishState() {
  app_bus_owner::mutateState(fillStateFn, nullptr);
}

// ---- Saved list and table record (cycle 16, plan 16 §6.6 items 3-4) -------
// The SAVED list the UI shows: every registered user pattern (registry order)
// and the row of the active pattern (-1 when the active pattern is not a user
// pattern). Built under the bus mutex by mutateSaved; the UI task copies it
// with app_bus::readSaved and never walks the user tier itself (plan 16 I7).
// The key is the pattern's name_key: both registration sites of this file
// (LoadDsl, CaptureStop) register under the same text they store there.
//
// UI notification (cycle 16, plan 16 §6.6 item 4): a publish that changed the
// list or its active row is followed by ui_update_saved(). The list changes
// only at the two registration sites, which notify after every publish there
// (a re-registered scratch_dsl or a capture key rewritten in place (F8) keeps
// the count). Everywhere else publishSaved() reports whether the entry count or
// the active row differs from the previous publish. s_saved_shape starts as
// savedInit leaves the bus list (count 0, active -1). Written by the manager
// task, and by setup() before any task that submits commands is started.
struct SavedShape { uint8_t count; int8_t active; };
static SavedShape s_saved_shape = {0, -1};
static void fillSavedFn(app::SavedList* l, void* arg) {
  const PatternRef* active = gActivePattern;
  const char* active_key = nullptr;
  const size_t n = PatternLibrary::userCount();
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* r = PatternLibrary::userByIndex(i);
    if (!r) continue;
    (void)app::savedAdd(l, r->name_key, r->slot_count, r->degrees, r->channel_mask);
    if (r == active) active_key = r->name_key;
  }
  app::savedSetActive(l, active_key);
  SavedShape* out = static_cast<SavedShape*>(arg);
  out->count  = l->count;
  out->active = l->active;
}
// True when the entry count or the active row changed with this publish.
static bool publishSaved() {
  SavedShape now = {0, -1};
  app_bus_owner::mutateSaved(fillSavedFn, &now);
  const bool changed = (now.count != s_saved_shape.count) || (now.active != s_saved_shape.active);
  s_saved_shape = now;
  return changed;
}

// Publishes the pattern in gActivePattern: the table record (for the WAVE
// view's copy), AppState and the saved list, in that order. Called wherever
// gActivePattern is written, before any ui_* call of the same command (plan
// 16 I9), and before a replaced table is freed (I8). A null pattern publishes
// an empty record, so no reader can still copy from a table freed afterwards.
// Returns publishSaved()'s result.
static bool publishActive() {
  const PatternRef* p = gActivePattern;
  if (p) {
    app_bus_owner::setActiveTable(p->table, p->slot_count, p->degrees, p->channel_mask);
  } else {
    app_bus_owner::setActiveTable(nullptr, 0, 0, 0);
  }
  publishState();
  return publishSaved();
}

// The values app_bus::readLive returns (plan 16 §6.6 item 7): the RPM on the
// output and the engine's edge counter and cycle length. Each read is one
// aligned word; called from the reader's task, never from an ISR.
static void liveFn(app::Live* l) {
  l->rpm_now  = sweepCurrentRpm();
  l->edge     = gGen.getEdgeCounter();
  l->cycle_us = gGen.getCycleDurationUs();
}

// Index of a built-in pattern pointer, or -1 when it is not a built-in (a
// user, DSL or loaded table has no dropdown row). Used by the boot restore
// and the SelectNamed command (cycle 14, G7).
static int builtinIndexOf(const PatternRef* p) {
  for (size_t i = 0; i < PatternLibrary::builtinCount(); ++i) {
    if (PatternLibrary::builtinByIndex(i) == p) {
      return (int)i;
    }
  }
  return -1;
}

// A refusal that apply() makes before it touches the timer or the table
// (plan 14 D3 step 2, enter()): the engine is left exactly as it was.
static bool isPreCommitRefusal(GenError e) {
  switch (e) {
    case GenError::NOT_INITIALIZED:
    case GenError::NO_TABLE:
    case GenError::BAD_SLOT_COUNT:
    case GenError::BAD_RPM:
    case GenError::BUFFER_OVERFLOW:
    case GenError::PERIOD_TOO_SHORT:
    case GenError::WRONG_CORE:
      return true;
    default:
      return false;
  }
}

// The only caller of the generator apply (cycle 14, rev 2). A failed apply can
// fail-stop the engine (plan 14 D3); only when this call turned a running
// engine into a stopped one are gRunning and the UI brought in line.
// `err` (optional) receives the refusal reason returned by this apply call
// (plan 15 D15), never a value read back from the shared error word.
static bool applyChecked(const PatternRef& ref, uint32_t rpm, GenError* err = nullptr) {
  const bool was = gGen.isRunning();
  const GenError e = gGen.applyR(ref, rpm);
  if (e == GenError::OK) {
    return true;
  }
  if (err) *err = e;
  Serial.printf("[gen] apply failed: %s\n", genErrorString(e));
  if (was && !gGen.isRunning()) {
    gRunning = false;
    publishState();
    s_fault_stop = true;
    ui_update_running(false);
    Serial.printf("[gen] output stopped\n");
  }
  return false;
}

// UI text for a refused pattern apply: the captured reason, or a fixed text
// if the reason was lost (another task overwrote the shared error word).
static const char* applyFailText(GenError e) {
  const char* t = genErrorString(e);
  return (t && t[0]) ? t : "Pattern apply failed";
}

// Try to apply a PatternRef on the TABLE backend; preserves lastGood on
// failure. Returns the ref pointer that is actually active after the call
// (nullptr if rollback occurred and no previous ref was active).
// `err` receives the reason of the refused apply of `ref`, captured before
// any rollback: a rollback that succeeds sets the generator's last error
// back to OK, so callers must not read lastError() after this call.
static const PatternRef* applyPatternRef(const PatternRef* ref, uint32_t rpm, GenError* err) {
  *err = GenError::OK;
  if (!ref) return gActivePattern;
  if (applyChecked(*ref, rpm, err)) {
    // Switched away from whatever was active. Nothing is freed here: the
    // DSL scratch table stays registered until a LoadDsl replaces it (D9).
    gActivePattern = ref;
    const bool savedChanged = publishActive();
    ui_update_channels(ref->channel_mask, gGen.getInverted());
    if (savedChanged) ui_update_saved();   // a SAVED row became or stopped being active
    return ref;
  }
  // Rollback to last good if we have one. Skipped (cycle 14, B5 orchestrator
  // decision) when the refused apply left the engine running the old
  // pattern untouched: re-applying it would only restart it at edge 0. A
  // rollback runs only when the engine actually stopped or changed.
  if (gActivePattern &&
      !(gGen.isRunning() && isPreCommitRefusal(*err))) {
    (void)applyChecked(*gActivePattern, rpm);
  }
  return gActivePattern;
}

// SelectNamed and SelectSaved (cycle 16, plan 16 §6.6 item 6): one path for
// both, so their success and failure paths, replies and log lines are the
// same. `key` is not null. Manager task only.
static void selectByKey(const char* key, uint8_t* lastGoodPattern) {
  const PatternRef* p = PatternLibrary::findByKey(key);
  if (!p) {
    ui_show_error("Unknown pattern key");
    return;
  }
  GenError err = GenError::OK;
  const PatternRef* applied = applyPatternRef(p, gCfg.rpm, &err);
  if (applied == p) {
    if (p->name_key) {
      strncpy(s_settings.pattern_key, p->name_key, sizeof(s_settings.pattern_key) - 1);
      s_settings.pattern_key[sizeof(s_settings.pattern_key) - 1] = '\0';
      (void)NvsStore::setPatternKey(p->name_key);
    }
    // Dropdown sync (cycle 14, G7). A user pattern has its row in the
    // SAVED category (cycle 16, plan 16 §6.6 item 6, §15.1 B-2): the UI
    // resyncs the saved list and selects the active row.
    const int bidx = builtinIndexOf(p);
    if (bidx >= 0) {
      gPatternIdx = (uint8_t)bidx;
      *lastGoodPattern = gPatternIdx;
      ui_update_pattern(gPatternIdx);
    } else {
      ui_update_saved();
    }
    uiClearError();
  } else {
    // Refused: the dropdown goes back to the active pattern's row; for a
    // pattern that is not a built-in through the saved-list resync (item 6).
    if (builtinIndexOf(p) >= 0) {
      ui_update_pattern(gPatternIdx);
    } else {
      ui_update_saved();
    }
    ui_show_error(applyFailText(err));
    Serial.printf("[main] named pattern apply failed: %s\n", applyFailText(err));
  }
}

// --- Manager task ----------------------------------------------------------

// Loopback diagnostic text (M6.2): AppNotes.loopback_error, written by the
// manager task only. 95 chars + NUL — enough for the captureLoopbackErrorMsg
// snprintf payload. A null or empty text leaves the stored one (sticky).
static void notesLoopbackErrorFn(app::AppNotes* n, void* arg) {
  app::notesSetLoopbackError(n, static_cast<const char*>(arg));
}

// ---- Engine health reporting (cycle 14, plan 14 D4-D7, D13, D15, D16) ----
// Manager task only. Every line is printed here, never under the generator
// lock (I7). Formats are fixed by plan 14 section 6.10.

// Reports one detector event: serial line, UI error slot, s_stall_active.
static void reportHealthEvent(const GenHealth& h) {
  const bool moving = (h.count1 != h.count0);
  switch (h.event) {
    case stall_detect::Event::Stalled: {
      const char* action = !h.recover_tried ? "none"
                         : (h.recover_ok ? "rearm:ok" : "rearm:failed");
      Serial.printf("[gen] STALL n=%lu age_ms=%lu limit_ms=%lu bound_ticks=%llu rpm=%lu "
                    "edge=%u count=0x%08lx%08lx alarm=0x%016llx moving=%d action=%s\n",
                    (unsigned long)h.stall_count, (unsigned long)h.age_ms,
                    (unsigned long)h.limit_ms, (unsigned long long)h.bound_ticks,
                    (unsigned long)h.rpm, (unsigned)h.edge,
                    (unsigned long)(h.count0 >> 32), (unsigned long)(h.count0 & 0xFFFFFFFFull),
                    (unsigned long long)slot_period::kAlarmTicks, moving ? 1 : 0, action);
      s_stall_active = true;
      ui_show_error(kStallText);
      break;
    }
    case stall_detect::Event::Persisting:
      Serial.printf("[gen] STALL-PERSIST n=%lu age_ms=%lu count=0x%08lx%08lx moving=%d\n",
                    (unsigned long)h.stall_count, (unsigned long)h.age_ms,
                    (unsigned long)(h.count0 >> 32), (unsigned long)(h.count0 & 0xFFFFFFFFull),
                    moving ? 1 : 0);
      s_stall_active = true;
      ui_show_error(kStallText);
      break;
    case stall_detect::Event::Resumed:
    case stall_detect::Event::Cleared: {
      // A stall ended by a fail-stop (failed re-arm, failed START re-arm or
      // failed apply restart) is a fault, not an operator stop: cause=fault,
      // and the stall text stays until the operator starts or stops
      // (G8 fix round; plan 14 section 6.10 lists edges|rearm|stop only).
      const bool fault = (h.event == stall_detect::Event::Cleared) && !h.running && s_fault_stop;
      const char* cause = (h.event == stall_detect::Event::Resumed) ? "edges"
                        : (h.running ? "rearm" : (fault ? "fault" : "stop"));
      Serial.printf("[gen] STALL-END n=%lu cause=%s\n", (unsigned long)h.stall_count, cause);
      if (!fault) {
        s_stall_active = false;
        ui_show_error("");
      }
      break;
    }
    default:
      break;
  }
}

// "<n>" or "-" for a value that is absent or unreadable (negative).
static const char* intOrDash(char* buf, size_t len, int v) {
  if (v < 0) return "-";
  snprintf(buf, len, "%d", v);
  return buf;
}

// The STAT line (D7). `h` is this pass's health poll.
static void printStatLine(const GenHealth& h) {
  char nvs[12];
  char from[12];
  const char* pat = (gActivePattern && gActivePattern->name_key && gActivePattern->name_key[0])
                        ? gActivePattern->name_key : "-";
  Serial.printf("STAT run=%d rpm=%lu base=%lu pat=%s inv=0x%02x sweep=%u per=%llu stall=%lu "
                "stalled=%d rej=%lu edge=%u nvs=%s from=%s stk=%lu\n",
                gGen.isRunning() ? 1 : 0, (unsigned long)h.rpm, (unsigned long)s_settings.rpm, pat,
                (unsigned)gGen.getInverted(), (unsigned)s_settings.sweep_mode,
                (unsigned long long)h.period_ticks, (unsigned long)h.stall_count,
                h.stalled ? 1 : 0, (unsigned long)h.rpm_rejects, (unsigned)h.edge,
                intOrDash(nvs, sizeof(nvs), NvsStore::storedSchema()),
                intOrDash(from, sizeof(from), NvsStore::migratedFrom()),
                (unsigned long)uxTaskGetStackHighWaterMark(nullptr));
}

// Busy-loop iterations counted for 200 ms (D16). n is volatile so the loop
// is not folded.
static uint32_t countBusy200ms() {
  volatile uint32_t n = 0;
  const uint32_t t0 = (uint32_t)micros();
  while ((uint32_t)micros() - t0 < 200000u) n = n + 1u;
  return n;
}

// Progress token as the stall detector forms it (D4): changes whenever at
// least one alarm was served, also when the edge counter wraps to the same
// value (the cycle start then differs).
static uint64_t progressToken() {
  return ((uint64_t)gGen.getCycleStartUs() << 16) | (uint64_t)gGen.getEdgeCounter();
}

// ISRCOST (D16): the share of busy-loop iterations lost while the output
// runs, times the slot period, is the full cost of one alarm. Bench only:
// the output is off for 200 ms and lower-priority core-1 tasks wait 400 ms.
// `h` is the manager's latest health poll. A stalled output, or one that
// served no alarm during the running window, has no alarm cost to measure:
// the command refuses instead of printing cost 0 (G8 fix round).
static void runIsrCost(const GenHealth& h) {
  if (!gGen.isRunning() || s_settings.sweep_mode != SWEEP_OFF) {
    Serial.printf("ERR ISRCOST needs running output and sweep off\n");
    return;
  }
  if (h.stalled) {
    Serial.printf("ERR ISRCOST output stalled\n");
    return;
  }
  const uint64_t period_ticks = h.period_ticks;
  const uint64_t tok0 = progressToken();
  const uint32_t n_run = countBusy200ms();
  if (progressToken() == tok0) {
    Serial.printf("ERR ISRCOST no alarm during the 200 ms window\n");
    return;
  }
  (void)gGen.stop();
  const uint32_t n_stop = countBusy200ms();
  (void)gGen.start();
  uint64_t cost_ns = 0;
  uint32_t load_pct = 0;
  if (n_stop > n_run) {
    const uint64_t lost = (uint64_t)(n_stop - n_run);
    cost_ns = lost * period_ticks * (1000000000ull / slot_period::kTimerHz) / n_stop;
    load_pct = (uint32_t)(lost * 100u / n_stop);
  }
  Serial.printf("[gen] ISRCOST period_ticks=%llu n_run=%lu n_stop=%lu cost_ns=%llu load_pct=%lu\n",
                (unsigned long long)period_ticks, (unsigned long)n_run,
                (unsigned long)n_stop, (unsigned long long)cost_ns, (unsigned long)load_pct);
}

void managerTask(void*) {
  app_bus_owner::Item it{};
  SignalConfig lastGood = gCfg;
  uint8_t lastGoodPattern = gPatternIdx;

  // 100 ms tick cadence for the loopback comparison loop (TODO 3 / M6.2).
  const uint32_t tickIntervalMs = 100;

  // Engine health (cycle 14). On this task's stack, not static RAM.
  GenHealth health{};
  bool statPending = false;        // Status command: print after this pass's poll
  uint32_t rejReported = 0;        // rpm_rejects value last reported by RPM-LIMIT
  uint32_t rejLastMs = 0;          // millis() of the last RPM-LIMIT line
  bool rejEverReported = false;

  for (;;) {
    // Block up to one tick interval; either dispatch a command or fall
    // through to the periodic-maintenance section.
    const bool got = app_bus_owner::receive(&it, tickIntervalMs);

    if (got) {
    const app::Command& c = it.cmd;
    switch (c.type) {
      case app::CmdType::SetRpm: {
        const uint32_t requested = (uint32_t)c.u.val;
        const uint32_t clamped = constrain(requested, 100u, 6000u);

        const GenError err = gGen.setRpmR(clamped);   // this call's reason (D15)
        if (err == GenError::OK) {
          gCfg.rpm = clamped;
          s_settings.rpm = clamped;
          publishState();
          sweepSetBaseRpm(clamped);
          NvsStore::setRpmDebounced(clamped);
          lastGood = gCfg;
          uiClearError();
          if (clamped != requested) ui_update_rpm(clamped);
        } else {
          // Failure branch as before: nothing stored or saved, previous RPM
          // shown. A period refusal (cycle 14, D15) names its reason.
          ui_update_rpm(gCfg.rpm);
          if (err == GenError::PERIOD_TOO_SHORT) {
            ui_show_error(genErrorString(err));
            Serial.printf("[main] MSG_SET_RPM %u rejected: %s\n",
                          (unsigned)clamped, genErrorString(err));
          } else {
            ui_show_error("Invalid RPM");
          }
        }
        break;
      }

      case app::CmdType::Start: {
        const GenError err = gGen.startR();   // this call's reason (plan 15 D15)
        if (err == GenError::OK) {
          gRunning = true;
          publishState();
          ui_update_running(true);
          clearFaultStop();   // operator acted: release a kept fault-stop text
          uiClearError();
        } else {
          ui_show_error(genErrorString(err));
          Serial.printf("[main] MSG_START rejected: %s\n", genErrorString(err));
        }
        break;
      }

      case app::CmdType::Stop: {
        const GenError err = gGen.stopR();   // this call's reason (plan 15 D15)
        if (err == GenError::OK) {
          gRunning = false;
          publishState();
          ui_update_running(false);
          clearFaultStop();   // operator acted: release a kept fault-stop text
          ui_show_error("");
        } else {
          ui_show_error(genErrorString(err));
          Serial.printf("[main] MSG_STOP rejected: %s\n", genErrorString(err));
        }
        break;
      }

      case app::CmdType::SetInvert: {
        const bool requested = (c.u.val != 0);
        gGen.setInverted(requested ? 0x01u : 0x00u);
        gInverted = ((gGen.getInverted() & 0x01u) != 0);
        s_settings.invert_mask = gGen.getInverted();
        publishState();
        (void)NvsStore::setInvertMask(s_settings.invert_mask);
        ui_update_inverted(gInverted);
        uiClearError();
        break;
      }

      // ------------------------------------------------------------------
      // M3.4 — string-keyed pattern selection (TABLE backend).
      // ------------------------------------------------------------------
      case app::CmdType::SelectBuiltin: {
        const size_t idx = (size_t)(uint32_t)c.u.val;
        const PatternRef* p = PatternLibrary::builtinByIndex(idx);
        if (!p) {
          ui_show_error("Bad builtin index");
          break;
        }
        GenError err = GenError::OK;
        const PatternRef* applied = applyPatternRef(p, gCfg.rpm, &err);
        if (applied == p) {
          gPatternIdx = (uint8_t)idx;
          if (p->name_key) {
            strncpy(s_settings.pattern_key, p->name_key, sizeof(s_settings.pattern_key) - 1);
            s_settings.pattern_key[sizeof(s_settings.pattern_key) - 1] = '\0';
            (void)NvsStore::setPatternKey(p->name_key);
          }
          lastGoodPattern = gPatternIdx;
          uiClearError();
          ui_update_pattern(gPatternIdx);
        } else {
          ui_update_pattern(gPatternIdx);
          ui_show_error(applyFailText(err));
          Serial.printf("[main] pattern apply failed: %s\n", applyFailText(err));
        }
        break;
      }

      case app::CmdType::SelectNamed: {
        const char* key = c.u.key;
        if (!key) break;
        selectByKey(key, &lastGoodPattern);
        // The key is not owned (Command.h: a stable key pointer returned by
        // Host::resolveKey, .rodata for built-ins); it is never freed here.
        break;
      }

      // SAVED row of the UI (cycle 16, plan 16 §6.6 item 6): the SelectNamed
      // paths, with a key the command owns (Command.h). The text is freed on
      // every path, also when it is null or unknown.
      case app::CmdType::SelectSaved: {
        const char* key = c.u.text;
        if (key) selectByKey(key, &lastGoodPattern);
        app_bus::textFree(key);
        break;
      }

      case app::CmdType::LoadDsl: {
        // No error text is kept: its only reader (the LCD builder) is gone
        // (cycle 16, plan 16 D18). A compile or apply failure leaves the
        // active pattern and the scratch table as they were.
        const char* src = c.u.text;
        if (!src) break;
        DslResult r = dslCompile(src);
        if (r.ok) {
          if (applyChecked(r.pattern, gCfg.rpm)) {
            // Manager owns the PSRAM table now; track via PatternLibrary
            // under a transient key so it survives until next overwrite.
            PatternRef old = s_scratch_dsl;
            (void)PatternLibrary::unregisterUser("scratch_dsl");
            r.pattern.name_key = "scratch_dsl";
            (void)PatternLibrary::registerUserPattern("scratch_dsl", r.pattern);
            s_scratch_dsl  = r.pattern;
            gActivePattern = PatternLibrary::findByKey("scratch_dsl");
            // Publish the new table, then free the replaced one (D9, I8).
            (void)publishActive();
            if (old.table) dslFree(old);
            ui_update_saved();   // the list changed: scratch_dsl (re)registered, active (§6.6 item 4)
            uiClearError();
          } else {
            dslFree(r.pattern);
          }
        }
        // Free the owned DSL source text passed from the sender (plan 15 I7).
        app_bus::textFree(src);
        break;
      }

      case app::CmdType::SetSweep: {
        SweepConfig cfg{};
        cfg.low_rpm        = c.u.sweep.low_rpm;
        cfg.high_rpm       = c.u.sweep.high_rpm;
        cfg.mode           = (SweepMode)c.u.sweep.mode;
        cfg.interval_us    = c.u.sweep.interval_us;
        cfg.waypoints      = nullptr;
        cfg.waypoint_count = 0;
        sweepSet(cfg);
        s_settings.sweep_low_rpm     = cfg.low_rpm;
        s_settings.sweep_high_rpm    = cfg.high_rpm;
        s_settings.sweep_mode        = (uint8_t)cfg.mode;
        s_settings.sweep_interval_us = cfg.interval_us;
        publishState();
        (void)NvsStore::setSweep(cfg.low_rpm, cfg.high_rpm,
                                 (uint8_t)cfg.mode, cfg.interval_us);
        uiClearError();
        break;
      }

      case app::CmdType::CaptureStart: {
        const uint16_t revs = (uint16_t)((uint32_t)c.u.val ? (uint32_t)c.u.val : 2u);
        if (!captureStart(board::signalPins().capture_in, revs)) {
          ui_show_error("Capture start failed");
        } else {
          uiClearError();
        }
        break;
      }

      case app::CmdType::CaptureStop: {
        PatternRef captured{};
        if (captureFetchPattern(captured)) {
          // Register under timestamped key. Use a static buffer per slot —
          // PatternLibrary stores by value but the key must outlive
          // registration; reserve a small ring of buffers.
          static char s_cap_keys[4][32];
          static uint8_t s_cap_idx = 0;
          snprintf(s_cap_keys[s_cap_idx], sizeof(s_cap_keys[0]),
                   "captured_%lu", (unsigned long)millis());
          const char* key = s_cap_keys[s_cap_idx];
          s_cap_idx = (s_cap_idx + 1) % 4;
          captured.name_key = key;
          (void)PatternLibrary::registerUserPattern(key, captured);
          // Republished whether or not the registration succeeded: a fifth
          // capture rewrites a ring key in place (plan 16 D10, F8). The UI
          // is told either way, since the rename keeps the entry count.
          (void)publishSaved();
          ui_update_saved();
          uiClearError();
        } else {
          if (publishSaved()) ui_update_saved();
          ui_show_error("No capture data");
        }
        break;
      }

      case app::CmdType::SaveUser: {
        // Payload carries BOTH the target key and the DSL source
        // (owned texts from the sender; manager frees both after consuming).
        const char* name = c.u.save.name;
        const char* dsl  = c.u.save.src;
        if (!name) {
          // No name → nothing to save. Free whatever source slipped through.
          if (dsl) app_bus::textFree(dsl);
          break;
        }
        if (dsl && dsl[0] != '\0') {
          // Preferred path: caller (DSL editor) supplied the canonical source.
          if (!PatternStorage::saveDsl(name, dsl)) {
            ui_show_error("Save failed");
          } else {
            uiClearError();
          }
        } else if (gActivePattern) {
          // Fallback (serial CLI path with no source on hand): write a
          // minimal placeholder DSL that references the active key. This
          // is best-effort — a real round-trip requires the source.
          char placeholder[96];
          snprintf(placeholder, sizeof(placeholder),
                   "// saved alias of %s\n", gActivePattern->name_key
                                              ? gActivePattern->name_key
                                              : "(active)");
          (void)PatternStorage::saveDsl(name, placeholder);
        }
        app_bus::textFree(name);
        if (dsl) app_bus::textFree(dsl);
        break;
      }

      // ---- Cycle 14 diagnostics (serial only; plan 14 D6, D7, D16) ----
      case app::CmdType::Status:
        // Printed after this pass's health poll below, so the line shows
        // the engine after every earlier message.
        statPending = true;
        break;

      case app::CmdType::DebugStall:
        if (gGenInstance.debugFreezeTimer()) {
          Serial.printf("[gen] STALLTEST: timer stopped behind the engine\n");
        } else {
          Serial.printf("[gen] STALLTEST: not done (output not running or generator unavailable)\n");
        }
        break;

      case app::CmdType::DebugIsrCost:
        runIsrCost(health);
        break;

      // ---- Synchronous calls (cycle 15, plan 15 D7): serial LOAD, DELETE, s ----
      // Run here so the manager is the only writer of the siggen namespace and
      // the pattern files (I9). The manager allocates nothing.
      case app::CmdType::ReadUserDsl: {
        const bool found = c.u.read.dst != nullptr &&
                           PatternStorage::loadDsl(c.u.read.name, c.u.read.dst, c.u.read.cap);
        if (it.result) {
          it.result->status = found ? app::CallStatus::Ok : app::CallStatus::NotFound;
          it.result->text   = nullptr;   // the adapter makes the copy (plan 15 §6.8)
        }
        break;
      }

      case app::CmdType::DeleteUser: {
        const bool removed = PatternStorage::deletePattern(c.u.name);
        if (it.result) {
          it.result->status = removed ? app::CallStatus::Ok : app::CallStatus::NotFound;
          it.result->text   = nullptr;
        }
        break;
      }

      case app::CmdType::SaveSettings:
        NvsStore::saveAll(s_settings);
        if (it.result) {
          it.result->status = app::CallStatus::Ok;
          it.result->text   = nullptr;
        }
        break;
    }  // switch (c.type)
    // Every commit of this command is done: release a waiting caller.
    app_bus_owner::complete(it);
    }  // if (got)

    // ---- Periodic maintenance (runs once per tick interval) ----
    //
    // Stall detector (cycle 14, D4/D5): one poll every pass. The generator
    // re-arms once per stall; this task reports.
    if (gGen.healthPoll((uint32_t)micros(), &health)) {
      const bool stallCountChanged = (s_stall_count != health.stall_count);
      s_stall_count = health.stall_count;
      // A failed recovery (or a failed START re-arm) fail-stops the engine.
      // gRunning still true here means no operator STOP did it (the Stop
      // command clears gRunning first), so it is a fault stop. Latched before the
      // event is reported, so a Cleared in this same poll already reads it.
      const bool faultStopped = gRunning && !health.running;
      if (faultStopped) s_fault_stop = true;
      reportHealthEvent(health);
      // Bring gRunning and the UI in line, as applyChecked does.
      if (faultStopped) {
        gRunning = false;
      }
      if (faultStopped || stallCountChanged) {
        publishState();
      }
      if (faultStopped) {
        ui_update_running(false);
        Serial.printf("[gen] output stopped\n");
      }
      // Period refusals (D15): at most one line per second.
      if (health.rpm_rejects != rejReported) {
        const uint32_t nowMs = (uint32_t)millis();
        if (!rejEverReported || nowMs - rejLastMs >= 1000u) {
          Serial.printf("[gen] RPM-LIMIT rejects=%lu rpm=%lu period_ticks=%llu min_ticks=%llu\n",
                        (unsigned long)health.rpm_rejects, (unsigned long)health.rpm,
                        (unsigned long long)health.period_ticks,
                        (unsigned long long)slot_period::minPeriodTicks(slot_period::kTimerHz));
          rejReported = health.rpm_rejects;
          rejLastMs = nowMs;
          rejEverReported = true;
        }
      }
    }
    if (statPending) {
      printStatLine(health);
      statPending = false;
    }

    //
    // Debounced RPM commit (Agent C): commits the most recent setRpmDebounced()
    // value to NVS only after kRpmDebounceMs has elapsed since the last call.
    NvsStore::tickRpmDebounce();

    // Loopback validator (TODO 3 / M6.2): on each tick, compare the most
    // recent captured edge deltas against the expected pattern's slot
    // period at the live RPM. Sticky error → AppNotes.loopback_error
    // (copied whole under the bus mutex; readers copy).
    captureLoopbackTick(s_settings.rpm);
    if (captureLoopbackHasError()) {
      const char* msg = captureLoopbackErrorMsg();
      if (msg && *msg) {
        app_bus_owner::mutateNotes(notesLoopbackErrorFn, const_cast<char*>(msg));
      }
    }

    (void)lastGoodPattern;
  }
}

// =====================================================
// Cycle 7 — WiFi link telemetry hooks (Agent E)
