// test/reference/ref16_manager.cpp - wrapper around the frozen manager and boot text of the
// c16-B5 commit (plan 16 D15, A6). The includes reproduce what src/main.cpp includes above the
// frozen range; `manager.inc` and `boot.inc` are the byte-exact ranges (check E6.3) and are
// compiled unchanged. The boot block was inside setup(); it is wrapped in a function here.
#include <Arduino.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/queue.h"

#include "CkpGenerator.h"
#include "EdgePulseCapture.h"
#include "LittleFSInit.h"
#include "PatternRef.h"
#include "PatternLibrary.h"
#include "NvsStore.h"
#include "Sweep.h"
#include "PatternStorage.h"
#define DSL_HAS_SIGNAL_CONFIG 1   // CkpGenerator.h declares SignalConfig and GapPosition already
#include "Dsl.h"
#include "CaptureRecorder.h"
#include "board.h"
#include "SerialLog.h"
#include "AppBus.h"
#include "app_bus_owner.h"
#include "ui_lvgl.h"
#include "app_core/UiPolicy.h"
#include "TableCkpGenerator.h"
#include "SlotPeriod.h"

#include "world16.h"

// Cycle 17 (U16, plan 17 D7): the executor now shows the compiler's text when a LoadDsl source does
// not compile. The frozen text is unchanged; the same delta is applied here, around its one
// dslCompile call, so the differential keeps its size and covers the new line.
static DslResult ref16_dslCompile(const char* src) {
  DslResult r = dslCompile(src);
  if (!r.ok) ui_show_error(r.error[0] ? r.error : "DSL compile error");
  return r;
}
#define dslCompile ref16_dslCompile

// The frozen text defines setup()-side helpers this harness does not call.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "manager.inc"
#pragma GCC diagnostic pop

static void ref16BootBlock() {
#include "boot.inc"
}

// The frozen side of one stream: the settings the NVS load would have produced, then the boot
// block, then the endless manager loop (it ends in the receive shim, which exits the child).
void ref16RunStream(const w16::Scenario& sc) {
  w16::begin(sc);
  s_settings = NvsStore::Settings{};
  snprintf(s_settings.pattern_key, sizeof s_settings.pattern_key, "%s", w16::bootKey());
  s_settings.rpm = sc.boot_rpm;
  s_settings.invert_mask = sc.boot_invert;
  s_settings.sweep_low_rpm = sc.boot_low;
  s_settings.sweep_high_rpm = sc.boot_high;
  s_settings.sweep_mode = sc.boot_mode;
  s_settings.sweep_interval_us = sc.boot_interval;
  w16::tr("BOOT");
  publishState();   // setup(): the first commit, after app_bus_owner::begin (plan 16 §20.4)
  ref16BootBlock();
  w16::tr("LOOP");
  managerTask(nullptr);
}
