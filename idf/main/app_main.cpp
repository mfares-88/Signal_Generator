// idf/main/app_main.cpp - composition root of the ESP-IDF image (cycle 21, plan 21 §6.5).
//
// The twin of src/main.cpp: the same port tables, objects and order. Differences, and only these
// (plan 21 §6.5): platformBegin() first (console UART driver on core 0); EspClock and ConsoleLog
// for the Arduino clock and Serial log; the boot banner names the board; heap figures from
// heap_caps_get_free_size; no EdgePulseCapture object (D15; its reports are discarded on the S3);
// no WiFi link (D10): LinkMode::Unavailable is reported once and ExecPorts.net stays null; the loop
// is the body of loop() without the capture fetch. LittleFS mount and smoke test are the IDF twin
// (sg_platform/fs_littlefs.cpp), the serial CLI is sg_platform/serial_cli_uart.cpp.
//
// Wiring only: no pin number (board::signalPins()), no board-private header, no header of
// lib/ckp_capture, no Arduino header (I7). Threads (D8): this task (app_main) is the main task on
// core 1, priority 1, 16 KiB (idf/sdkconfig.defaults); it begins the generator, so the pulse
// engine's home core and timer ISR core are 1; the manager task is core 1, priority 3, 12,288 B;
// ui_init() and every ui_task_handler() run here (I11).
//
// APIs checked against ESP-IDF v6.0.2: esp_flash_get_size (spi_flash/include/esp_flash.h:79),
// esp_psram_is_initialized / esp_psram_get_size (esp_psram/include/esp_psram.h:36, 43),
// heap_caps_get_free_size (heap/include/esp_heap_caps.h), xTaskCreatePinnedToCore,
// xTaskGetCurrentTaskHandle, ulTaskNotifyTake, xTaskNotifyGive, portMUX_TYPE /
// portENTER_CRITICAL (freertos).
//
// Bench image (CONFIG_SG_BENCH, D18): the bench:: calls below add the [bench] lines of §6.5; they
// are the only conditional code here, and the condition is the build variant, not a board or chip.
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/task.h"

#include "ConsoleLog.h"         // ports::ILog over the console UART (sg_platform)
#include "EspClock.h"           // ports::IClock over esp_timer (sg_platform)
#include "ExecBind.h"           // engine, clock and pattern tables (lib/app_exec)
#include "ExecLog.h"            // the log table
#include "GenLog.h"             // genLog(): one formatted write to a ports::ILog
#include "LittleFSInit.h"
#include "NvsStore.h"
#include "PatternDir.h"
#include "PulseEngineAdapter.h" // ports::IPulseEngine over TableCkpGenerator
#include "StoredDir.h"
#include "Sweep.h"
#include "TableCkpGenerator.h"
#include "app_bus_owner.h"
#include "app_core/Executor.h"
#include "app_core/UiPolicy.h"
#include "board.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_psram.h"
#include "exec_ports_esp.h"
#include "lv_pool_alloc.h"     // where lv_init() put LVGL's pool
#include "platform.h"
#include "serial_cli.h"
#include "store_fw.h"          // the profile store and library (lib/link_fw, cycle 20 FW1)
#include "ui_lvgl.h"
#include "sdkconfig.h"
#if CONFIG_SG_BENCH
#include "bench.h"             // bench image only (D18); compiled only then (CMakeLists.txt)
#include "esp_timer.h"
#endif

// ---- objects ----------------------------------------------------------------------------------
static TableCkpGenerator  gGen;
static PulseEngineAdapter gEngine(gGen);
static EspClock           gClock;
static ConsoleLog         gLog;     // every text line of this image goes through this sink

static app_exec::PatternDir gDir;
static app_exec::StoredDir gStored;
// Written by setup() (execInit, execLoad, execBoot) while the manager task waits for its
// notification, and afterwards by the manager task only (as src/main.cpp).
static app::Exec gExec;

static void logText(const char* text) { gLog.write(text, strlen(text)); }

static size_t freeInternal() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL); }
static size_t freePsram() { return heap_caps_get_free_size(MALLOC_CAP_SPIRAM); }

// ---- UI sink ----------------------------------------------------------------------------------
static void uiRpm(void*, uint32_t rpm) { ui_update_rpm(rpm); }
static void uiPattern(void*, uint8_t builtin_index) { ui_update_pattern(builtin_index); }
static void uiRunning(void*, bool running) { ui_update_running(running); }
static void uiInverted(void*, bool inverted) { ui_update_inverted(inverted); }
static void uiChannels(void*, uint8_t channel_mask, uint8_t invert_mask) {
  ui_update_channels(channel_mask, invert_mask);
}
static void uiError(void*, const char* text) { ui_show_error(text); }
static void uiSaved(void*) { ui_update_saved(); }

// ---- port tables ------------------------------------------------------------------------------
// net: no WiFi control in this image (D10); a null request answers Unsupported (Executor.h:230).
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
  app::NetOps{},
  exec_ports_esp::profileOps(),
};

// ---- profile store ------------------------------------------------------------------------------
// The player of the profile library (as src/main.cpp, cycle 20 FW1): `running` only.
static bool profRunning(void*) { return gExec.running; }

// ---- manager task (core 1) --------------------------------------------------------------------
static void managerTask(void*) {
  app_bus_owner::Item it{};
  const uint32_t tickIntervalMs = 100;
  (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  for (;;) {
    if (app_bus_owner::receive(&it, tickIntervalMs)) {
      app::execCommand(&gExec, gPorts, it.cmd, it.result);
      (void)app_exec::storedSync(&gStored);
      app_bus_owner::complete(it);
    }
    app::execTick(&gExec, gPorts);
  }
}

// ---- no WiFi link (D10) -------------------------------------------------------------------------
static void reportWifiUnavailable() {
  app::LinkReport off{};
  off.mode = app::LinkMode::Unavailable;
  app_bus::reportLink(off);
}

// ---- UI wiring ----------------------------------------------------------------------------------
static portMUX_TYPE s_ui_mux = portMUX_INITIALIZER_UNLOCKED;
static void uiLock()   { portENTER_CRITICAL(&s_ui_mux); }
static void uiUnlock() { portEXIT_CRITICAL(&s_ui_mux); }
static const ui::Deps kUiDeps = { uiLock, uiUnlock };

// =====================================================
// setup / loop
// =====================================================

static void setup() {
  // The console UART driver, installed on core 0 (D8, D13). False: nothing can be printed; the
  // application runs anyway.
  (void)platformBegin();

  // ---- Ports, before their first user ----
  TableCkpGenerator::setLog(&gLog);
  TableCkpGenerator::setClock(&gClock);
  NvsStore::setPorts(&gLog, &gClock);
  littleFsSetLog(&gLog);

  genLog(&gLog, "\n[boot] === Signal Generator (%s) ===\r\n", board::caps().name);
  uint32_t flash_bytes = 0;
  (void)esp_flash_get_size(nullptr, &flash_bytes);
  genLog(&gLog, "[boot] flash:   %u bytes\n", (unsigned)flash_bytes);
  genLog(&gLog, "[boot] psram:   found=%d size=%u bytes\n",
         (int)esp_psram_is_initialized(), (unsigned)esp_psram_get_size());
  genLog(&gLog, "[boot] heap:    free_internal=%u free_psram=%u\n",
         (unsigned)freeInternal(), (unsigned)freePsram());
#if CONFIG_SG_BENCH
  bench::resetReason(&gLog);
#endif

  // ---- LittleFS (the pack store's file system, D20) ----
  if (!initLittleFS()) {
    logText("[FS] LittleFS mount failed\r\n");
  }
  if (!littleFsSmokeTest()) {
    logText("[FS] LittleFS smoke test failed\r\n");
  }

  // ---- NVS: nvs_flash_init (inside NvsStore::begin) and the settings ----
  if (!NvsStore::begin()) {
    logText("[NVS] begin failed; defaults will apply\r\n");
  }
  static app::Settings loaded{};
  NvsStore::loadAll(&loaded);

  // ---- Generator init (from this task: home core = timer ISR core = 1) ----
  const board::SignalPins& pins = board::signalPins();
#if CONFIG_SG_BENCH
  bench::pinTest(&gLog);
  const bench::BeginMark benchMark = bench::beforeBegin();
#endif
  const bool genOk = gGen.begin(pins.ckp_out, pins.cam1_out, pins.cam2_out);
#if CONFIG_SG_BENCH
  bench::afterBegin(&gLog, benchMark, &gGen);
#endif
  genLog(&gLog, "[boot] generator init: %s (crank pin=%d cam1 pin=%d cam2 pin=%d)\n",
         genOk ? "OK" : "FAILED",
         (int)pins.ckp_out, (int)pins.cam1_out, (int)pins.cam2_out);
  if (!genOk) {
    genLog(&gLog, "[boot] generator error: %s\n",
           app::engErrText(PulseEngineAdapter::toEng(gGen.lastError())));
    ui_show_error("Generator init failed");
  }

  // Sweep task lives at priority 2 on core 1.
  if (!sweepInit(&gGen)) {
    logText("[SWP] sweep init failed\r\n");
  }

  // Live values for app_bus::readLive, before the UI starts.
  exec_ports_esp::setLiveEngine(&gEngine);
  app_bus_owner::setLiveSource(exec_ports_esp::liveSource);

  // ---- UI (the board starts its graphics runtime inside ui_init) ----
  const board::BoardCaps& bc = board::caps();
  const bool uiWanted = app::uiClassFor(bc.display_width, bc.display_height,
                                        bc.display_diag_mm) != app::UiClass::Headless;
  const bool uiOk = uiWanted && ui_init(kUiDeps);
  if (uiWanted && !uiOk) {
    logText("[UI] init failed; running defaults only\r\n");
  }
  if (uiWanted) {
    const int where = sg_lv_pool_where();
    genLog(&gLog, "[boot] lvgl:    pool=%s bytes=%u free_internal=%u free_psram=%u\n",
           where == 1 ? "psram" : (where == 2 ? "internal" : "none"), (unsigned)sg_lv_pool_bytes(),
           (unsigned)freeInternal(), (unsigned)freePsram());
  }

  // ---- executor, bus, stored list, profile store ----
  app_exec::patternDirInit(&gDir, exec_ports_esp::patternDirHooks(), &gClock);
  app::execInit(&gExec);

  const bool busOk = app_bus_owner::begin(xTaskGetCurrentTaskHandle());
  app::execLoad(&gExec, gPorts, loaded);
  app_exec::storedDirInit(&gStored, exec_ports_esp::storedDirHooks());
  exec_ports_esp::setStoredDir(&gStored);
  (void)app_exec::storedSync(&gStored);
  {
    link_fw::StoreFwConfig sc{};
    sc.log = &gLog;
    sc.player.running = profRunning;
    (void)link_fw::storeFwBegin(sc);
  }
  TaskHandle_t manager = nullptr;
  if (!busOk) {
    ui_show_error("Queue alloc failed");
  } else {
    const BaseType_t ok = xTaskCreatePinnedToCore(managerTask, "managerTask",
                                                   12288, nullptr, 3, &manager, 1);
    if (ok != pdPASS) {
      manager = nullptr;
      ui_show_error("Task create failed");
    } else {
      app_bus_owner::ownerStarted();
    }
  }

  // ---- Restore pattern, sweep, invert mask; start (the executor's boot block) ----
  app::execBoot(&gExec, gPorts, loaded);
  if (manager != nullptr) xTaskNotifyGive(manager);

  // ---- Serial CLI ----
  serialCliBegin();

  // ---- No WiFi link on this image (D10): reported once ----
  genLog(&gLog, "[boot] wifi:    not in this image\n");
  reportWifiUnavailable();

  // The UI's first values.
  ui_update_rpm(gExec.cfg_rpm);
  ui_update_pattern(gExec.pattern_idx);
  ui_update_running(gExec.running);
  ui_update_inverted(gExec.inverted);
  ui_update_channels(gExec.has_active ? gExec.active.channel_mask : 0x01,
                     gEngine.invert());
#if CONFIG_SG_BENCH
  bench::start(&gLog, &gEngine, manager);
#endif
}

static void loop() {
#if CONFIG_SG_BENCH
  const int64_t t0 = esp_timer_get_time();
#endif
  ui_task_handler();
  serialCliPoll();
#if CONFIG_SG_BENCH
  bench::loopTick(static_cast<uint32_t>((esp_timer_get_time() - t0) / 1000));
#endif
  vTaskDelay(pdMS_TO_TICKS(10));
}

extern "C" void app_main(void) {
  setup();
  for (;;) {
    loop();
  }
}
