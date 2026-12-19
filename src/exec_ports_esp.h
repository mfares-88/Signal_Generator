// src/exec_ports_esp.h - the executor's port tables over the Arduino / ESP-IDF code of this image
// (cycle 16, plan 16 §6.10, §20.10, G8).
//
// Every function behind these tables is a forward: one call of the real module with the same
// arguments, no condition and no loop, except the two listed in exec_ports_esp.cpp (the busy loop
// of ISRCOST, moved verbatim, and the loopback error test). Task context only.
#pragma once
#include <stdint.h>

#include "INetControl.h"
#include "IPulseEngine.h"
#include "PatternDir.h"
#include "StoredDir.h"
#include "app_core/AppState.h"
#include "app_core/Executor.h"

namespace exec_ports_esp {

// dslCompile, dslFree, captureFetchPattern (ctx unused).
app_exec::PatternDirHooks patternDirHooks();
// The directory's DSL functions (lib/app_exec/PatternDir) and the PatternStorage forwards;
// ctx = dir.
app::DslOps      dslOps(app_exec::PatternDir* dir);
// The directory's capture registration and the CaptureRecorder forwards; ctx = dir.
app::CaptureOps  captureOps(app_exec::PatternDir* dir);
app::SettingsOps settingsOps();   // NvsStore
app::SweepOps    sweepOps();      // lib/sweep
app::OwnerOps    ownerOps();      // app_bus_owner, app_bus::textFree; cycle 20: the report path
// Cycle 20 (plan 20 §6.2): request forwards to control->request (ctx = control; never blocks).
app::NetOps      netOps(ports::INetControl* control);
// Cycle 20, gate FW1 (plan 20 §20.3.5): always bound; forwards to link_fw::storeFwExec, which answers
// Unsupported while the store is off (ctx unused).
app::ProfileOps  profileOps();
app::DiagOps     diagOps();       // ISRCOST busy loop, kTimerHz, NvsStore read-back, stack mark

// Cycle 17 (plan 17 §5.7): the stored-source directory's hooks (list: listPatternsBounded, save:
// saveDslSafe, remove: deletePattern, tableSeq: app_bus_owner::tableSeq, publish:
// app_bus_owner::setStored then ui_update_saved; ctx unused). setStoredDir is called once in
// setup(), before the first storedSync, and binds DslOps save/remove/markStored to that directory.
app_exec::StoredDirHooks storedDirHooks();
void setStoredDir(app_exec::StoredDir* dir);

// The live source of app_bus::readLive (app_exec::liveFrom with sweepCurrentRpm). setLiveEngine
// is called once in setup(), before app_bus_owner::setLiveSource(liveSource).
void setLiveEngine(ports::IPulseEngine* engine);
void liveSource(app::Live* out);

}  // namespace exec_ports_esp
