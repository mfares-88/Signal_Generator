// src/exec_ports_esp.cpp - see exec_ports_esp.h (cycle 16, plan 16 §6.10, G8).
//
// Forwards only. The two control statements of this file (check E8.6):
//   1. the `while` of countBusy200ms, moved verbatim from the cycle-16 manager (D16);
//   2. the captureLoopbackHasError() test of capLoopbackPoll (the manager's loopback tick).
#include "exec_ports_esp.h"

#include <Arduino.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "AppBus.h"
#include "CaptureRecorder.h"
#include "Dsl.h"
#include "ExecBind.h"
#include "NvsStore.h"
#include "PatternStorage.h"
#include "SlotPeriod.h"
#include "Sweep.h"
#include "app_bus_owner.h"
#include "board.h"
#include "store_fw.h"
#include "ui_lvgl.h"

namespace exec_ports_esp {
namespace {

// The bus and the storage agree on the name buffer (cycle 17: StoredDirHooks::list passes
// app::kKeyBufLen rows to PatternStorage::listPatternsBounded).
static_assert(app::kKeyBufLen == PatternStorage::KEY_BUFLEN, "key buffer sizes differ");

// Text of the last dslCompile (cycle 17, U16): copied whatever the result; read through
// DslOps::lastError only after a compile that returned false. Manager task only.
char s_compile_error[sizeof(DslResult::error)] = {};

// The stored-source directory (cycle 17): written once in setup() before its first user.
app_exec::StoredDir* s_stored_dir = nullptr;

// ---- PatternDir hooks ----
// Dsl.h: on failure the table is nullptr, so the directory has nothing to free (plan 16 §20.10).
bool dirCompileHook(void*, const char* src, PatternRef* out) {
  const DslResult r = dslCompile(src);
  *out = r.pattern;
  memcpy(s_compile_error, r.error, sizeof s_compile_error);
  return r.ok;
}
const char* dirLastErrorHook(void*) { return s_compile_error; }
void dirFreeHook(void*, PatternRef* ref) { dslFree(*ref); }
bool dirCaptureFetchHook(void*, PatternRef* out) { return captureFetchPattern(*out); }

// ---- PatternStorage (DslOps); save and remove go through the stored directory (cycle 17) ----
bool storeSave(void*, const char* name, const char* src) {
  return app_exec::storedSave(s_stored_dir, name, src);
}
bool storeLoad(void*, const char* name, char* dst, uint16_t cap) {
  return PatternStorage::loadDsl(name, dst, cap);
}
bool storeRemove(void*, const char* name) { return app_exec::storedRemove(s_stored_dir, name); }
void dslMarkStored(void*, const char* name) { app_exec::storedMarkLoaded(s_stored_dir, name); }

// ---- StoredDir hooks (cycle 17) ----
size_t sdList(void*, char names[][app::kKeyBufLen], size_t max, size_t visit_max, bool* more) {
  return PatternStorage::listPatternsBounded(names, max, visit_max, more);
}
bool sdSave(void*, const char* name, const char* src) { return PatternStorage::saveDslSafe(name, src); }
bool sdRemove(void*, const char* name) { return PatternStorage::deletePattern(name); }
uint32_t sdTableSeq(void*) { return app_bus_owner::tableSeq(); }
void sdPublish(void*, const app::StoredList& l) {
  app_bus_owner::setStored(l);
  ui_update_saved();
}

// ---- CaptureRecorder (CaptureOps) ----
bool capStart(void*, uint16_t revs) { return captureStart(board::signalPins().capture_in, revs); }
const char* capLoopbackPoll(void*, uint32_t base_rpm) {
  captureLoopbackTick(base_rpm);
  if (!captureLoopbackHasError()) return nullptr;
  return captureLoopbackErrorMsg();
}

// ---- NvsStore (SettingsOps) ----
void nvsSetRpmDebounced(void*, uint32_t rpm) { NvsStore::setRpmDebounced(rpm); }
bool nvsSetInvertMask(void*, uint8_t mask) { return NvsStore::setInvertMask(mask); }
bool nvsSetPatternKey(void*, const char* key) { return NvsStore::setPatternKey(key); }
bool nvsSetSweep(void*, uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us) {
  return NvsStore::setSweep(low, high, mode, interval_us);
}
void nvsSaveAll(void*, const app::Settings& s) { NvsStore::saveAll(s); }
void nvsTick(void*) { NvsStore::tickRpmDebounce(); }

// ---- lib/sweep (SweepOps) ----
void swSet(void*, uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us) {
  sweepSet(SweepConfig{low, high, static_cast<SweepMode>(mode), interval_us, nullptr, 0});
}
void swSetBaseRpm(void*, uint32_t rpm) { sweepSetBaseRpm(rpm); }

// ---- app_bus_owner (OwnerOps) ----
void ownCommitState(void*, const app::AppState& s) { app_bus_owner::commitState(s); }
void ownSetActiveTable(void*, const app::TableInfo& info, const uint8_t* table) {
  app_bus_owner::setActiveTable(table, info.slot_count, info.degrees, info.channel_mask);
}
// The list walk is the directory's (plan 16 §20.1, §20.10).
void ownRepublishSaved(void*, const app::PatternDesc* active, app::SavedShape* now) {
  app_exec::SavedFill a = app_exec::savedFillFor(active, now);
  app_bus_owner::mutateSaved(app_exec::fillSavedThunk, &a);
}
// AppNotes.loopback_error (M6.2); a null or empty text leaves the stored one (sticky).
void notesLoopbackErrorFn(app::AppNotes* n, void* arg) {
  app::notesSetLoopbackError(n, static_cast<const char*>(arg));
}
void ownSetLoopbackError(void*, const char* text) {
  app_bus_owner::mutateNotes(notesLoopbackErrorFn, const_cast<char*>(text));
}
void ownTextFree(void*, const char* text) { app_bus::textFree(text); }
char* ownTextAlloc(void*, size_t bytes) { return app_bus::textAlloc(bytes); }
// Cycle 20 (plan 20 §6.2): the report path of the network commands.
bool ownTakeLinkReport(void*, app::LinkReport* out) { return app_bus_owner::takeLinkReport(out); }
bool ownTakeNetScan(void*, app::NetScan* out) { return app_bus_owner::takeNetScan(out); }
void ownPublishLink(void*, const app::LinkState& s) { app_bus_owner::setLink(s); }
void ownPublishScan(void*, const app::NetScan& s) { app_bus_owner::setNetScan(s); }

// ---- ports::INetControl (NetOps); ctx = the control. Never blocks (plan 20 §6.2 locking rule 1).
bool netRequest(void* ctx, const app::NetRequest& r) {
  return static_cast<ports::INetControl*>(ctx)->request(r);
}

// ---- the profile library (ProfileOps); ctx unused. Cycle 20, gate FW1 (plan 20 §20.3.5).
void profExec(void*, app::CmdType type, app::ProfileCall* call) { link_fw::storeFwExec(type, call); }

// ---- DiagOps ----
// Busy-loop iterations counted for 200 ms (D16). n is volatile so the loop
// is not folded.
static uint32_t countBusy200ms() {
  volatile uint32_t n = 0;
  const uint32_t t0 = (uint32_t)micros();
  while ((uint32_t)micros() - t0 < 200000u) n = n + 1u;
  return n;
}
uint32_t diagBusy(void*) { return countBusy200ms(); }
uint32_t diagTimerHz(void*) { return slot_period::kTimerHz; }
int32_t diagStoredSchema(void*) { return NvsStore::storedSchema(); }
int32_t diagMigratedFrom(void*) { return NvsStore::migratedFrom(); }
// The calling task's mark: the STAT line is printed by the manager task.
uint32_t diagStackFree(void*) { return (uint32_t)uxTaskGetStackHighWaterMark(nullptr); }

// ---- live source ----
ports::IPulseEngine* s_live_engine = nullptr;   // written once in setup(), before the UI starts

}  // namespace

app_exec::PatternDirHooks patternDirHooks() {
  return app_exec::PatternDirHooks{nullptr, dirCompileHook, dirFreeHook, dirCaptureFetchHook,
                                   dirLastErrorHook};
}

app::DslOps dslOps(app_exec::PatternDir* dir) {
  return app::DslOps{dir, app_exec::dirCompile, app_exec::dirDiscard, app_exec::dirAdopt,
                     app_exec::dirDropPrevious, storeSave, storeLoad, storeRemove,
                     app_exec::dirLastError, dslMarkStored};
}

app::CaptureOps captureOps(app_exec::PatternDir* dir) {
  return app::CaptureOps{dir, app_exec::dirCaptureStopAndRegister, capStart, capLoopbackPoll};
}

app::SettingsOps settingsOps() {
  return app::SettingsOps{nullptr, nvsSetRpmDebounced, nvsSetInvertMask, nvsSetPatternKey,
                          nvsSetSweep, nvsSaveAll, nvsTick};
}

app::SweepOps sweepOps() { return app::SweepOps{nullptr, swSet, swSetBaseRpm}; }

app::OwnerOps ownerOps() {
  return app::OwnerOps{nullptr, ownCommitState, ownSetActiveTable, ownRepublishSaved,
                       ownSetLoopbackError, ownTextFree, ownTextAlloc, ownTakeLinkReport,
                       ownTakeNetScan, ownPublishLink, ownPublishScan};
}

app::NetOps netOps(ports::INetControl* control) { return app::NetOps{control, netRequest}; }

app::ProfileOps profileOps() { return app::ProfileOps{nullptr, profExec}; }

app::DiagOps diagOps() {
  return app::DiagOps{nullptr, diagBusy, diagTimerHz, diagStoredSchema, diagMigratedFrom,
                      diagStackFree};
}

app_exec::StoredDirHooks storedDirHooks() {
  return app_exec::StoredDirHooks{nullptr, sdList, sdSave, sdRemove, sdTableSeq, sdPublish};
}

void setStoredDir(app_exec::StoredDir* dir) { s_stored_dir = dir; }

void setLiveEngine(ports::IPulseEngine* engine) { s_live_engine = engine; }

// rpm_now, edge, cycle_us in the manager's order (app_exec::liveFrom). Each value is one
// aligned word; called from the reader's task, never from an ISR.
void liveSource(app::Live* out) { app_exec::liveFrom(*s_live_engine, sweepCurrentRpm, out); }

}  // namespace exec_ports_esp
