// ESP32 Crankshaft Signal Generator - composition root (cycle 16, plan 16 §6.10, G8).
//
// This file is wiring only: it installs the ports, constructs the objects, binds the executor's
// port tables and runs the manager task. Every command, the boot restore and the periodic
// maintenance are the core executor (core/app_core/Executor.cpp, proof: test_app_executor_diff);
// the forwards to storage, sweep, capture, DSL and the bus owner are src/exec_ports_esp.cpp.
//
// All inputs flow through the application bus (ports/AppBus.h) as app::Command values; the
// manager task is the bus owner: it alone executes commands and commits AppState / AppNotes.
// No pin number lives in this file: board::signalPins() of the board file compiled into this
// image (boards/jc4827w543/board_jc4827w543.cpp) supplies them.

#include <Arduino.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"

#include "ArduinoClock.h"       // ports::IClock (lib/clock_arduino)
#include "EdgePulseCapture.h"
#include "ExecBind.h"           // engine, clock and pattern tables (lib/app_exec)
#include "ExecLog.h"            // the log table
#include "GenLog.h"             // genLog(): one formatted write to a ports::ILog
#include "LittleFSInit.h"
#include "NvsStore.h"
#include "PatternDir.h"
#include "PulseEngineAdapter.h" // ports::IPulseEngine over TableCkpGenerator
#include "SerialLog.h"          // ports::ILog over Serial (plan 15 D13)
#include "Sweep.h"
#include "TableCkpGenerator.h"
#include "TelHooks.h"           // WifiLinkTelemetry over app_bus
#include "app_bus_owner.h"
#include "app_core/Executor.h"
#include "app_core/UiPolicy.h"
#include "board.h"
#include "exec_ports_esp.h"
#include "lv_pool_alloc.h"     // where lv_init() put LVGL's pool (plan 19 D1b)
#include "player_table.h"      // the table player of the profile library (lib/link_fw, cycle 20 FW3)
#include "serial_cli.h"
#include "store_fw.h"          // the profile store and library (lib/link_fw, cycle 20 FW1)
#include "ui_lvgl.h"
#include "wifi_link.h"

// ---- objects ----------------------------------------------------------------------------------
static TableCkpGenerator  gGen;
static PulseEngineAdapter gEngine(gGen);
static ArduinoClock       gClock;
static SerialLog          gLog;     // every text line of this image goes through this sink
static EdgePulseCapture   capRX;

// The pattern directory (scratch DSL table, capture key ring): one instance, static storage, never
// copied (the registry keeps pointers to its key ring).
static app_exec::PatternDir gDir;
// The stored DSL sources the UI lists (cycle 17, plan 17 D3): setup() and the manager task only.
static app_exec::StoredDir gStored;
// Written by setup() (execInit, execLoad, execBoot) while the manager task waits for setup()'s
// notification, and afterwards by the manager task only; setup() reads five fields once at its
// end (E8.9).
static app::Exec gExec;

// A fixed text, written as given (the former println lines carry their CR LF).
static void logText(const char* text) { gLog.write(text, strlen(text)); }

// ---- UI sink: the executor's notifications to the UI (plan 16 §6.10) --------------------------
static void uiRpm(void*, uint32_t rpm) { ui_update_rpm(rpm); }
static void uiPattern(void*, uint8_t builtin_index) { ui_update_pattern(builtin_index); }
static void uiRunning(void*, bool running) { ui_update_running(running); }
static void uiInverted(void*, bool inverted) { ui_update_inverted(inverted); }
static void uiChannels(void*, uint8_t channel_mask, uint8_t invert_mask) {
  ui_update_channels(channel_mask, invert_mask);
}
static void uiError(void*, const char* text) { ui_show_error(text); }
static void uiSaved(void*) { ui_update_saved(); }

// ---- port tables ----------------------------------------------------------------------------
// Built during static initialisation, before setup(); the manager task reads them only.
static const app::ExecPorts gPorts = {
  app_exec::engineOps(&gEngine),
  app_exec::clockOps(&gClock),
  app_exec::patternOps(),
  exec_ports_esp::dslOps(&gDir),
  exec_ports_esp::captureOps(&gDir),
  exec_ports_esp::settingsOps(),
  exec_ports_esp::sweepOps(),
  exec_ports_esp::ownerOps(),
  app::UiSink{nullptr, uiRpm, uiPattern, uiRunning, uiInverted, uiChannels, uiError, uiSaved},
  app_exec::execLogOps(&gLog),
  exec_ports_esp::diagOps(),
  exec_ports_esp::netOps(wifiLinkNetControl()),   // cycle 20: always bound (plan 20 §6.10 item 6)
  exec_ports_esp::profileOps(),   // cycle 20 FW1: always bound; Unsupported while the store is off
};

// ---- profile store and table player (cycle 20, plan 20 §20.3.5, §20.3.6, gates FW1, FW3) ----------
// The two tables lent to the profile library (D-L21: 1-degree raster, 360 or 720 slots), in internal
// RAM (.bss). app_profile rasters into the idle one and hands it to the player (lib/link_fw/
// player_table), which applies it through app::execPlayTable from the manager task. The engine copies
// a table into its own playback buffer with the timer stopped: the ISR never reads these.
static uint8_t s_play_tables[2][link_fw::kPlayerTableBytes];

// ---- manager task (core 1) --------------------------------------------------------------------
// Block up to one tick interval for a command; run it, release a waiting caller once every commit
// of the command is done, then the periodic maintenance (health poll, STAT, RPM debounce,
// loopback), whether or not a command arrived.
static void managerTask(void*) {
  app_bus_owner::Item it{};
  const uint32_t tickIntervalMs = 100;
  // setup() gives this once the executor's boot block has returned: no command and no tick before.
  (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  for (;;) {
    if (app_bus_owner::receive(&it, tickIntervalMs)) {
      // A profile command that did not come through callFromLink is answered Unsupported unrun (G-R2 F-R2).
      if (app_bus_owner::admit(it)) app::execCommand(&gExec, gPorts, it.cmd, it.result);
      (void)app_exec::storedSync(&gStored);   // rescan after a save or delete; marker upkeep
      link_fw::playerTablePublish();          // profile.status reads this copy, never gExec (G-R2 F-R1)
      app_bus_owner::complete(it);
    }
    app::execTick(&gExec, gPorts);
    link_fw::playerTablePublish();
  }
}

// ---- WiFi link (cycle 7) --------------------------------------------------------------------
// onLink: wifi_link pushes IP/SSID/mode here on every interface IP change. The updater is
// cross-core-safe (it stashes under the UI's pending-record lock and applies on the UI task).
static void wlOnLink(const char* ip, const char* ssid, const char* mode) {
  ui_update_link(ip, ssid, mode);
}
static WifiLinkTelemetry gWifiHooks;   // filled once in setup(), read by the wifi_link task

// Cycle 20 (plan 20 §21.4, A-R4-5): the manager task's stack mark for the wifi_link mem: line.
// s_manager is written once in setup() before wifiLinkInit; read by the wifi_link task.
static TaskHandle_t s_manager = nullptr;
static uint32_t mgrStackFree() {
  return s_manager != nullptr ? (uint32_t)uxTaskGetStackHighWaterMark(s_manager) : 0u;
}

// WiFi was not started (plan 20 §6.10 item 6, F3): the owner then answers every Net* command with
// Unsupported without calling NetOps.request, and the WIFI page says so.
static void reportWifiUnavailable() {
  app::LinkReport off{};
  off.mode = app::LinkMode::Unavailable;
  app_bus::reportLink(off);
}

// ---- UI wiring (cycle 16, plan 16 D5, §6.7) ---------------------------------------------------
// The pending-notification lock of the UI: a short critical section around the record that
// ui_update_* write from any task and ui_task_handler() harvests. Not callable from an ISR.
static portMUX_TYPE s_ui_mux = portMUX_INITIALIZER_UNLOCKED;
static void uiLock()   { portENTER_CRITICAL(&s_ui_mux); }
static void uiUnlock() { portEXIT_CRITICAL(&s_ui_mux); }
static const ui::Deps kUiDeps = { uiLock, uiUnlock };

// =====================================================
// Arduino setup/loop
// =====================================================

void setup() {
  Serial.begin(921600);
  delay(250);

  // ---- Ports, before their first user (plan 16 §6.10, check E8.5) ----
  TableCkpGenerator::setLog(&gLog);     // the generator's [gen] lines
  TableCkpGenerator::setClock(&gClock); // the cycle start of apply()
  NvsStore::setPorts(&gLog, &gClock);   // [NVS] lines, RPM debounce clock
  littleFsSetLog(&gLog);                // [LittleFS] lines

  logText("\n[boot] === ESP32-S3 Signal Generator ===\r\n");
  genLog(&gLog, "[boot] flash:   %u bytes\n", (unsigned)ESP.getFlashChipSize());
  genLog(&gLog, "[boot] psram:   found=%d size=%u bytes\n",
         (int)psramFound(), (unsigned)ESP.getPsramSize());
  genLog(&gLog, "[boot] heap:    free_internal=%u free_psram=%u\n",
         (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());

  // ---- LittleFS (gated on -DSIGGEN_USE_LITTLEFS=1; no-op on WROOM) ----
  if (!initLittleFS()) {
    logText("[FS] LittleFS mount failed\r\n");
  }
  if (!littleFsSmokeTest()) {
    logText("[FS] LittleFS smoke test failed\r\n");
  }

  // ---- NVS: load the settings before applying anything ----
  if (!NvsStore::begin()) {
    logText("[NVS] begin failed; defaults will apply\r\n");
  }
  static app::Settings loaded{};
  NvsStore::loadAll(&loaded);

  // ---- Generator init ----
  // All three channels (crank, cam1, cam2) are driven via begin(). The pins are
  // board::signalPins() of the board file (a locked pin table); each is checked inside
  // TableCkpGenerator::begin() against board::outputPinRefusal() of the same board file, and a
  // refused pin is logged with the board's reason (genOk == false).
  const board::SignalPins& pins = board::signalPins();
  const bool genOk = gGen.begin(pins.ckp_out, pins.cam1_out, pins.cam2_out);
  genLog(&gLog, "[boot] generator init: %s (crank pin=%d cam1 pin=%d cam2 pin=%d)\n",
         genOk ? "OK" : "FAILED",
         (int)pins.ckp_out, (int)pins.cam1_out, (int)pins.cam2_out);
  if (!genOk) {
    genLog(&gLog, "[boot] generator error: %s\n",
           app::engErrText(PulseEngineAdapter::toEng(gGen.lastError())));
  }
  if (!genOk) {
    ui_show_error("Generator init failed");
  }

  // Sweep task lives at priority 2 on Core 1.
  if (!sweepInit(&gGen)) {
    logText("[SWP] sweep init failed\r\n");
  }

  const bool capOk = capRX.begin(pins.capture_in);
  if (!capOk) {
    logText("[CAP] queue/interrupt init failed\r\n");
  }

  // Live values for app_bus::readLive, before the UI starts (plan 16 §6.5).
  exec_ports_esp::setLiveEngine(&gEngine);
  app_bus_owner::setLiveSource(exec_ports_esp::liveSource);

  // The UI starts when this board's display gives a UI class (plan 16 D7); a
  // headless board runs without it. ui_init starts the board's graphics runtime.
  const board::BoardCaps& bc = board::caps();
  const bool uiWanted = app::uiClassFor(bc.display_width, bc.display_height,
                                        bc.display_diag_mm) != app::UiClass::Headless;
  const bool uiOk = uiWanted && ui_init(kUiDeps);
  if (uiWanted && !uiOk) {
    logText("[UI] init failed; running defaults only\r\n");
  }
  if (uiWanted) {   // lv_init() inside ui_init took the pool; this heap figure is after the UI start
    const int where = sg_lv_pool_where();
    genLog(&gLog, "[boot] lvgl:    pool=%s bytes=%u free_internal=%u free_psram=%u\n",
           where == 1 ? "psram" : (where == 2 ? "internal" : "none"), (unsigned)sg_lv_pool_bytes(),
           (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
  }

  // The executor and its pattern directory (plan 16 §20.2).
  app_exec::patternDirInit(&gDir, exec_ports_esp::patternDirHooks(), &gClock);
  app::execInit(&gExec);

  // Bus queue (16 items), state mutex and call semaphore. setup() runs in the
  // Arduino loop task, the only task that may use app_bus::call (plan 15 I13).
  // The first commit gives readers the loaded settings at once (plan 16 §20.4).
  const bool busOk = app_bus_owner::begin(xTaskGetCurrentTaskHandle());
  app::execLoad(&gExec, gPorts, loaded);
  // The stored-source list (cycle 17): first scan, with the file system and the bus up.
  app_exec::storedDirInit(&gStored, exec_ports_esp::storedDirHooks());
  exec_ports_esp::setStoredDir(&gStored);
  (void)app_exec::storedSync(&gStored);
  // The profile store opens before the manager task starts (plan 20 §20.3.5): file-system room,
  // PSRAM buffers, the probe of the four file operations, then the pack. Off: the [store] off: line,
  // and every profile command answers Unsupported.
  {
    // The player runs the profile through the executor (gExec, gPorts); without a started generator
    // there is no player and apply / phase.set answer Unsupported (cut C-FW2's state). `running`
    // refuses put and delete while the output runs (D-L22) either way.
    link_fw::StoreFwConfig sc{};
    sc.log = &gLog;
    sc.player = link_fw::playerTableBind(&gExec, &gPorts, genOk);
    sc.tables[0] = s_play_tables[0];
    sc.tables[1] = s_play_tables[1];
    (void)link_fw::storeFwBegin(sc);
  }
  TaskHandle_t manager = nullptr;
  if (!busOk) {
    ui_show_error("Queue alloc failed");
  } else {
    // 12,288 B from cycle 20 FW1 (plan 21.7): the owner now runs store, codec and compile.
    const BaseType_t ok = xTaskCreatePinnedToCore(managerTask, "managerTask",
                                                   12288, nullptr, 3, &manager, 1);
    if (ok != pdPASS) {
      manager = nullptr;
      ui_show_error("Task create failed");
    } else {
      app_bus_owner::ownerStarted();   // from here app_bus::call may wait for the manager
    }
  }

  // ---- Restore pattern, sweep, invert mask; start (the executor's boot block) ----
  app::execBoot(&gExec, gPorts, loaded);
  link_fw::playerTablePublish();   // before any task reads it (the manager waits for the notification)
  if (manager != nullptr) xTaskNotifyGive(manager);

  // ---- Serial CLI ----
  serialCliBegin();

  // ---- Cycle 7: WiFi companion-app transport ----
  // Spawns the wifi_link task (Core 0, prio 1), brings up WiFi (STA-with-
  // timeout or SoftAP fallback), advertises mDNS, and serves NDJSON over TCP
  // 3333. A SECOND transport onto the SAME application bus - never a new backend.
  // Must run AFTER the bus queue exists + the generator is started (above) so the
  // first inbound control frame has a live queue and the first telemetry
  // frame reads a valid snapshot.
  // Ruling G9-R2 (plan 19 §4.2): with LVGL's pool in internal RAM (PSRAM missing or short) the
  // internal heap left is at the level that aborted once WiFi started (F24), so the WiFi link is
  // not started; display, touch, generator, serial CLI and storage run as usual. The two lines in
  // the else branch keep their original indentation (no line of c19-base is removed, row U0.5).
  // Cycle 20: both branches without a WiFi task report LinkMode::Unavailable (rows W.9, m5).
  s_manager = manager;
  if (sg_lv_pool_where() == 2) {
    genLog(&gLog, "[boot] wifi:    skipped: LVGL pool is in internal RAM (PSRAM missing or short)\n");
    ui_show_error("No PSRAM: WiFi off");
    app::LinkReport off{};
    off.mode = app::LinkMode::Unavailable;
    app_bus::reportLink(off);
  } else {
  gWifiHooks = app_exec::telHooks(wlOnLink);
  gWifiHooks.mgrStackFree = mgrStackFree;
  gWifiHooks.profilePlay = link_fw::playerTableBound;   // FW3: caps.features profile_play and phase
  if (!wifiLinkInit(&gWifiHooks)) {
    genLog(&gLog, "[boot] wifi:    not started: queue or task could not be created\n");
    reportWifiUnavailable();
  }
  }

  // The UI's first values: the executor's state after the boot block, and the engine's mask.
  ui_update_rpm(gExec.cfg_rpm);
  ui_update_pattern(gExec.pattern_idx);
  ui_update_running(gExec.running);
  ui_update_inverted(gExec.inverted);
  ui_update_channels(gExec.has_active ? gExec.active.channel_mask : 0x01,
                     gEngine.invert());
}

void loop() {
  ui_task_handler();

  CaptureReport r{};
  (void)capRX.fetch(r, 0);

  serialCliPoll();

  vTaskDelay(pdMS_TO_TICKS(10));
}
