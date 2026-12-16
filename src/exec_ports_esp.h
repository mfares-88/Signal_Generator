// src/exec_ports_esp.h - the executor's port tables over the Arduino / ESP-IDF code of this image
// (cycle 16, plan 16 §6.10, §20.10, G8).
//
// Every function behind these tables is a forward: one call of the real module with the same
// arguments, no condition and no loop, except the two listed in exec_ports_esp.cpp (the busy loop
// of ISRCOST, moved verbatim, and the loopback error test). Task context only.
#pragma once
#include <stdint.h>

#include "IPulseEngine.h"
#include "PatternDir.h"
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
app::OwnerOps    ownerOps();      // app_bus_owner, app_bus::textFree
app::DiagOps     diagOps();       // ISRCOST busy loop, kTimerHz, NvsStore read-back, stack mark

// The live source of app_bus::readLive (app_exec::liveFrom with sweepCurrentRpm). setLiveEngine
// is called once in setup(), before app_bus_owner::setLiveSource(liveSource).
void setLiveEngine(ports::IPulseEngine* engine);
void liveSource(app::Live* out);

}  // namespace exec_ports_esp
