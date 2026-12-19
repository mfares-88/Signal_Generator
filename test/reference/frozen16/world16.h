// test/reference/frozen16/world16.h - the scripted world behind both sides of the executor
// differential test (plan 16 §6.11, D15): the frozen manager text sees it through the shims of
// frozen16/shim and the wrapper ref16_manager.cpp; the executor sees it through port fakes written
// in the test. Every outward call of either side lands here, is recorded as one trace line, and
// is answered from the same seeded script, so equal call sequences give equal traces.
//
// One stream = one scenario = one forked process per side (the frozen managerTask has an endless
// loop, loop locals and function-local statics that cannot be reset).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "app_core/AppState.h"
#include "app_core/Command.h"
#include "app_core/Saved.h"
#include "PatternRef.h"

namespace w16 {

struct Rng {
  uint64_t s;
  uint32_t next();
  uint32_t below(uint32_t n) { return n ? next() % n : 0; }
};

// Engine health as the fake engine reports it; both sides convert it to their own struct.
struct HealthRaw {
  uint8_t  event;   // 0 None, 1 Stalled, 2 Persisting, 3 Resumed, 4 Cleared
  bool     running, stalled, recover_tried, recover_ok;
  uint32_t stall_count, rpm_rejects, rpm, age_ms, limit_ms;
  uint64_t period_ticks, bound_ticks, count0, count1;
  uint16_t edge;
};

// One step of a stream = one receive attempt of the manager task.
struct Step {
  bool     is_cmd = false;   // false: nothing arrived, the maintenance pass runs on its own
  uint8_t  type = 0;         // app::CmdType
  int32_t  val = 0;
  uint16_t pick = 0, pick2 = 0;   // selectors: key kind / source index
  uint16_t low = 0, high = 0;
  uint8_t  mode = 0;
  uint32_t interval = 0;
  bool     has_result = false;
  uint32_t advance_us = 0;   // virtual time added before the step
  // Engine health script for the maintenance pass of this step.
  bool     hp_poll = false;
  uint8_t  hp_event = 0;
  bool     hp_failstop = false, hp_tried = false, hp_ok = false, hp_moving = false;
  uint8_t  hp_rej = 0;
};

struct Scenario {
  uint64_t seed = 0;
  std::vector<Step> steps;
  // Boot block inputs (the values NvsStore::loadAll would have produced).
  uint8_t  boot_key_kind = 0;   // 0 empty, 1 built-in, 2 unknown text, 3 "scratch_dsl"
  uint8_t  boot_key_idx = 0;
  uint32_t boot_rpm = 1000;
  uint8_t  boot_invert = 0;
  uint16_t boot_low = 500, boot_high = 5000;
  uint8_t  boot_mode = 0;
  uint32_t boot_interval = 1000;
  // World parameters.
  uint32_t clock_start_us = 0;
  int      schema = 3, from = -1;
  unsigned stack = 4000;
  uint32_t fault_per_mille = 0;   // engine, capture and storage faults
  bool     no_alarm = false;      // the engine's progress token never moves
  bool     engine_starts_running = false;
};

Scenario makeScenario(uint64_t seed, int nsteps);
const char* bootKey();   // the pattern key the boot block finds in the loaded settings

// ---- run control -------------------------------------------------------------------------
void begin(const Scenario& sc);            // resets the world (call in a fresh child)
std::string& trace();
void tr(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void serialWrite(const char* bytes, size_t n);
uint32_t fnv(const uint8_t* p, size_t n);
// Runs body(arg) in a forked child; returns its trace. *ok is false when the child did not end
// normally (a sanitizer abort, a crash, a hang).
std::string runForked(void (*body)(void*), void* arg, bool* ok, std::string* why);
// Ends the child: appends the closing lines, writes the trace to the pipe, _exit(0).
[[noreturn]] void finishChild();

// ---- the step source (the receive of the manager) ------------------------------------------
// Builds the next step's command (owned texts allocated here). Returns false when the script is
// used up: the caller then ends the run. *got is false for a step without a command.
bool nextStep(app::Command* cmd, app::CallResult** result, bool* got);
void stepBoundary();   // registry and counters dump; called at the start of every receive

// ---- clock ---------------------------------------------------------------------------------
uint32_t microsRead();   // +13 us per call
uint32_t millisRead();   // no advance

// ---- engine --------------------------------------------------------------------------------
// Codes 0..9 are the ten GenError / EngErr values in order.
int      engApply(const uint8_t* slots, uint16_t n, uint16_t degrees, uint32_t rpm);
int      engSetRpm(uint32_t rpm);
int      engStart();
int      engStop();
void     engSetInvert(uint8_t mask);
uint8_t  engInvert();
bool     engRunning();
bool     engHealthPoll(uint32_t now_us, HealthRaw* out);
bool     engFreeze();
uint16_t engEdge();
uint32_t engCycleStart();
uint32_t engCycleDur();

// ---- settings, storage, sweep, capture, UI, owner, text ---------------------------------------
void nvsSetRpmDebounced(uint32_t rpm);
bool nvsSetInvert(uint8_t mask);
bool nvsSetKey(const char* key);
bool nvsSetSweep(uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us);
void nvsSaveAll(const char* key, uint32_t rpm, uint8_t inv, uint16_t low, uint16_t high,
                uint8_t mode, uint32_t interval_us);
void nvsTick();
int  nvsSchema();
int  nvsFrom();
unsigned stackFree();

bool psSave(const char* name, const char* src);
bool psLoad(const char* name, char* dst, size_t cap);
bool psDelete(const char* name);

void wSweepSet(uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us);
void wSweepBase(uint32_t rpm);

bool        capStart(uint8_t pin, uint16_t revs);
bool        capFetch(PatternRef* out);   // fills a table from the test arena
void        loopTick(uint32_t rpm);
bool        loopHasError();
const char* loopMsg();

void uiRpm(uint32_t rpm);
void uiPattern(uint8_t idx);
void uiRunning(bool on);
void uiInverted(bool on);
void uiError(const char* msg);
void uiChannels(uint8_t mask, uint8_t invert);
void uiSaved();

void ownState(const app::AppState& s);
void ownSaved(const app::SavedList& l);
void ownTable(const uint8_t* table, uint16_t n, uint16_t degrees, uint8_t mask);
void ownLoopback(const char* text);
void ownComplete(const app::CallResult* r);

char* textAlloc(size_t n);
void  textFree(const char* p);

}  // namespace w16
