// core/app_core/Executor.h - the command executor (cycle 16, plan 16 §6.10, decisions D12-D18).
// The manager task and the boot block of src/main.cpp at c16-B5, as a port: the core calls out
// through the function tables below (each `{ void* ctx; functions taking ctx first }`) and holds
// no platform name. Semantics = the manager, statement for statement: the order of engine calls,
// settings writes, state commits, UI notifications and log lines inside every command and inside
// the tick is preserved (proof: test_app_executor_diff). Implementation: Executor.cpp (G7).
//
// Frames: every function of Executor.cpp keeps a frame of at most 512 B (purity P10); `Exec` is
// static, no SavedList and no line buffer lives on a core stack.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "app_core/AppState.h"
#include "app_core/Command.h"
#include "app_core/Engine.h"
#include "app_core/Net.h"
#include "app_core/ProfileCmd.h"
#include "app_core/Saved.h"

namespace app {

// The seven fields of NvsStore::Settings, same order (NvsStore then uses this type).
struct Settings {
  char     pattern_key[kKeyBufLen];
  uint32_t rpm;
  uint8_t  invert_mask;
  uint16_t sweep_low_rpm;
  uint16_t sweep_high_rpm;
  uint8_t  sweep_mode;
  uint32_t sweep_interval_us;
};

// One pattern as the directory describes it. `handle` is the identity inside the directory
// (what pointer equality was in the manager); builtin_index is the dropdown row, -1 = not a
// built-in (a user, DSL or captured table). The table is owned by the directory.
struct PatternDesc {
  const void*  handle;
  const char*  key;
  EngineTable  table;
  uint8_t      channel_mask;
  int16_t      builtin_index;
};

// Shape of the published saved list: what the executor compares to decide whether the UI is told.
struct SavedShape { uint8_t count; int8_t active; };

// ---- function tables ---------------------------------------------------------------------------
struct EngineOps {      // bound to ports::IPulseEngine by lib/app_exec/ExecBind
  void* ctx;
  EngErr   (*apply)(void* ctx, const EngineTable& table, uint32_t rpm);
  EngErr   (*setRpm)(void* ctx, uint32_t rpm);
  EngErr   (*start)(void* ctx);
  EngErr   (*stop)(void* ctx);
  void     (*setInvert)(void* ctx, uint8_t mask);
  uint8_t  (*invert)(void* ctx);
  bool     (*running)(void* ctx);
  bool     (*healthPoll)(void* ctx, uint32_t now_us, Health* out);
  bool     (*debugFreeze)(void* ctx);
  uint16_t (*edgeCounter)(void* ctx);
  uint32_t (*cycleStartUs)(void* ctx);
};

struct ClockOps {       // bound to ports::IClock by ExecBind
  void* ctx;
  uint32_t (*nowMs)(void* ctx);
  uint32_t (*nowUs)(void* ctx);
};

struct PatternOps {     // bound to PatternLibrary by ExecBind; false: no such pattern
  void* ctx;
  bool (*builtin)(void* ctx, size_t index, PatternDesc* out);
  bool (*byKey)(void* ctx, const char* key, PatternDesc* out);
};

// The DSL seam (D16). Deleting the DSL after Phase 6 deletes this table, four Command types and
// their executor cases. compile() returns no error text (D18).
// Bytes the executor reads of a stored DSL source, terminator included (= kLoadBufLen of lib/app_host).
constexpr size_t kDslSourceCap = 2048;

struct DslOps {         // compile/discard/adopt/dropPrevious: lib/app_exec/PatternDir
  void* ctx;
  // Compiles src into a candidate (a table the directory owns until adopt or discard).
  bool (*compile)(void* ctx, const char* src, PatternDesc* out);
  // Frees the candidate (the engine refused it).
  void (*discard)(void* ctx);
  // Registers the candidate as the scratch pattern ("scratch_dsl": the earlier entry is
  // unregistered first, the earlier table is kept alive) and returns the registered description.
  // registered->handle == nullptr: the registry did not take the entry (user tier full). The
  // directory still owns the table as its scratch table; the executor then has no active
  // pattern, as the manager had when its findByKey("scratch_dsl") returned nullptr (plan 16 §20).
  void (*adopt)(void* ctx, PatternDesc* registered);
  // Frees the table that adopt replaced. Called only after the new table is published (I8).
  void (*dropPrevious)(void* ctx);
  // PatternStorage forwards.
  bool (*save)(void* ctx, const char* name, const char* src);
  bool (*load)(void* ctx, const char* name, char* dst, uint16_t cap);
  bool (*remove)(void* ctx, const char* name);
  // cycle 17. Either may be nullptr (a table built without them): the executor tests both.
  // Text of the last compile() that returned false; owned by the directory, valid until the next
  // compile(). nullptr or "": no text.
  const char* (*lastError)(void* ctx);
  // The table now playing was compiled from the stored source `name` (called after that table
  // and the saved list are published). The text is borrowed for the call.
  void (*markStored)(void* ctx, const char* name);
};

struct CaptureOps {
  void* ctx;
  // Fetches the finished capture and registers it under the next key of the four-buffer ring
  // (F8, verbatim). False: no capture data.
  bool (*stopAndRegister)(void* ctx);
  bool (*start)(void* ctx, uint16_t revolutions);
  // One loopback comparison at the base RPM. Returns the diagnostic text. nullptr or an empty
  // text both mean nothing to report; the executor tests both (plan 16 §20.12, R10).
  const char* (*loopbackPoll)(void* ctx, uint32_t base_rpm);
};

struct SettingsOps {    // bound to NvsStore forwards
  void* ctx;
  void (*setRpmDebounced)(void* ctx, uint32_t rpm);
  bool (*setInvertMask)(void* ctx, uint8_t mask);
  bool (*setPatternKey)(void* ctx, const char* key);
  bool (*setSweep)(void* ctx, uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us);
  void (*saveAll)(void* ctx, const Settings& s);
  void (*tick)(void* ctx);   // the debounce clock
};

struct SweepOps {
  void* ctx;
  void (*set)(void* ctx, uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us);
  void (*setBaseRpm)(void* ctx, uint32_t rpm);
};

struct OwnerOps {       // bound to app_bus_owner forwards
  void* ctx;
  // Publishes the state record. The core fills every field the manager's fillStateFn filled
  // (stateInit, then the same assignments); the owner overwrites generation, drop_count and
  // notes_generation.
  void (*commitState)(void* ctx, const AppState& s);
  // Publishes the active table record (info.slot_count, degrees, channel_mask; valid = 0 and a
  // null table for "no pattern"). info.seq is assigned by the owner.
  void (*setActiveTable)(void* ctx, const TableInfo& info, const uint8_t* table);
  // Rebuilds the saved list from the pattern directory and publishes it. `active` is the active
  // pattern (nullptr: none); the row marked active is the user entry with that identity
  // (active->handle) - a built-in marks none. *now receives the shape of the published list;
  // the executor sets it to {0, -1} before the call, as the manager's publishSaved did.
  void (*republishSaved)(void* ctx, const PatternDesc* active, SavedShape* now);
  void (*setLoopbackError)(void* ctx, const char* text);
  // Frees a command-owned text (nullptr is allowed).
  void (*textFree)(void* ctx, const char* text);
  // cycle 17. A text the executor owns and frees with textFree. nullptr (the result, or the
  // member): out of memory.
  char* (*textAlloc)(void* ctx, size_t bytes);
  // cycle 20 (plan 20 §6.2). Last members, so positional initialisers that stop at textAlloc
  // still compile and leave these null; the executor tests each for null before use.
  // true: a waiting report was moved to *out (the bus keeps no copy).
  bool (*takeLinkReport)(void* ctx, LinkReport* out) = nullptr;
  bool (*takeNetScan)(void* ctx, NetScan* out) = nullptr;
  void (*publishLink)(void* ctx, const LinkState& s) = nullptr;   // the bus sets generation
  void (*publishScan)(void* ctx, const NetScan& s) = nullptr;     // the bus sets generation
};

struct UiSink {         // bound to ui_update_* thunks
  void* ctx;
  void (*rpm)(void* ctx, uint32_t rpm);
  void (*pattern)(void* ctx, uint8_t builtin_index);
  void (*running)(void* ctx, bool running);
  void (*inverted)(void* ctx, bool inverted);
  void (*channels)(void* ctx, uint8_t channel_mask, uint8_t invert_mask);
  void (*error)(void* ctx, const char* text);
  void (*saved)(void* ctx);
};

// ---- log events (D14) ---------------------------------------------------------------------------
enum class LogId : uint8_t {
  ApplyFailed, OutputStopped, SetRpmRejected, StartRejected, StopRejected, PatternApplyFailed,
  NamedApplyFailed, Stall, StallPersist, StallEnd, Stat, StallTestDone, StallTestNotDone,
  RpmLimit, BootStartFailed, IsrCostNeedsRunning, IsrCostStalled, IsrCostNoAlarm, IsrCost
};

// Every field not named for a LogId is 0 / nullptr / false:
//   ApplyFailed, StartRejected, StopRejected, PatternApplyFailed, NamedApplyFailed,
//     BootStartFailed ... text = reason
//   SetRpmRejected ........ u0 = RPM, text = reason
//   Stall ................. health, text = action (none, rearm:ok, rearm:failed)
//   StallPersist, RpmLimit  health
//   StallEnd .............. u0 = stall count, text = cause
//   Stat .................. health; flag = engine running; u0 = base RPM; text = pattern key
//                           or "-"; u1 = invert mask; u2 = sweep mode; i0 = stored schema;
//                           i1 = migrated from; u3 = stack free
//   IsrCost ............... q0 = period ticks; u0 = n_run; u1 = n_stop; q1 = cost ns;
//                           u2 = load percent
struct LogArgs {
  const Health* health;
  const char*   text;
  const char*   text2;
  uint32_t      u0, u1, u2, u3;
  int32_t       i0, i1;
  uint64_t      q0, q1;
  bool          flag;
};

struct LogOps {         // lib/app_exec/ExecLog -> ports::ILog
  void* ctx;
  void (*line)(void* ctx, LogId id, const LogArgs& args);
};

struct DiagOps {
  void* ctx;
  uint32_t (*busyCount200ms)(void* ctx);   // the busy loop of ISRCOST, verbatim
  uint32_t (*timerHz)(void* ctx);
  int32_t  (*storedSchema)(void* ctx);
  int32_t  (*migratedFrom)(void* ctx);
  uint32_t (*stackFree)(void* ctx);
};

struct ExecPorts {
  EngineOps   engine;
  ClockOps    clock;
  PatternOps  patterns;
  DslOps      dsl;
  CaptureOps  capture;
  SettingsOps settings;
  SweepOps    sweep;
  OwnerOps    owner;
  UiSink      ui;
  LogOps      log;
  DiagOps     diag;
  NetOps      net{};       // cycle 20: null request = no WiFi control in this build
  ProfileOps  profile{};   // cycle 20: null exec = no profile library (Unsupported)
};

// ---- the executor's own state ---------------------------------------------------------------------
// Plain data, one instance owned by the wiring (static). The variables of the manager task and of
// src/main.cpp that survive a command: s_settings, gCfg.rpm, gPatternIdx, gRunning, gInverted,
// gActivePattern, s_stall_active, s_fault_stop, s_stall_count, s_saved_shape, and the loop locals
// of managerTask (health, statPending, rejReported, rejLastMs, rejEverReported).
struct Exec {
  Settings    settings;
  uint32_t    cfg_rpm;          // gCfg.rpm: the operator's base RPM used by every apply
  uint8_t     pattern_idx;      // gPatternIdx: dropdown row of the active built-in
  bool        running;          // gRunning
  bool        inverted;         // gInverted
  bool        has_active;       // gActivePattern != nullptr
  PatternDesc active;           // valid iff has_active
  bool        stall_active;     // s_stall_active
  bool        fault_stop;       // s_fault_stop
  uint32_t    stall_count;      // s_stall_count
  SavedShape  saved_shape;      // s_saved_shape
  Health      health;           // the latest poll that returned true
  bool        stat_pending;
  uint32_t    rej_reported;
  uint32_t    rej_last_ms;
  bool        rej_ever_reported;
  NetState    net;              // cycle 20: LinkState and NetScan kept by the owner (NetExec.cpp)
};

// Resets every field to the manager's initial value: cfg_rpm 1000, pattern_idx 0, saved_shape
// {0, -1}, everything else 0 / false / empty.
void execInit(Exec* x);
// setup(), once: after execInit and after the bus exists, before the manager task is created.
// Stores `loaded` in x->settings and commits the state - the manager's first publishState(): the
// loaded settings, not running, not inverted, no pattern, stall count 0. Exactly one port call
// (owner.commitState); no other field of *x is written (plan 16 §20, ruling 4).
void execLoad(Exec* x, const ExecPorts& p, const Settings& loaded);
// setup(): the restore block of the manager. Copies `loaded` (the same value execLoad stored),
// restores the pattern (an unknown key or a failed lookup falls back to built-in 0, key
// "scratch_dsl" is unknown at boot), the sweep and the invert mask, starts the engine, commits
// the state. The commit before the restore is execLoad, called by the wiring.
void execBoot(Exec* x, const ExecPorts& p, const Settings& loaded);
// One command. `result` is nullptr for a queued command; for a synchronous one the executor sets
// status and text (nullptr). The caller completes the waiting caller afterwards.
void execCommand(Exec* x, const ExecPorts& p, const Command& c, CallResult* result);
// After every receive attempt, whether or not a command arrived (at most 100 ms apart): health
// poll, STAT, debounce tick, loopback.
void execTick(Exec* x, const ExecPorts& p);

// ---- the table player (cycle 20 gate G1b, plan 20 section 20.3.6) -------------------------------
// A caller-owned table: `key` and `slots` stay valid until the next execPlayTable or pattern change.
struct PlayTable { const char* key; const uint8_t* slots; uint16_t slot_count; uint16_t degrees; uint8_t channel_mask; };
// Makes the table the active pattern at the present RPM, through the executor's one engine apply.
// The key is shown and reported (state, table record) but not saved as the boot pattern. An engine
// refusal leaves the previous pattern playing and is returned (the apply path's own rollback).
EngErr execPlayTable(Exec* x, const ExecPorts& p, const PlayTable& t);
// True when the active pattern is the last PlayTable.
bool execProfileActive(const Exec* x);

}  // namespace app
