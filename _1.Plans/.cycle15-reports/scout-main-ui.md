# Cycle 15 scout: main.cpp, UI coupling, NVS triggers, wifi, dropdown

Source: scout agent report, saved by the orchestrator. graphify not installed; grep/sed fallback; lines confirmed by opening files.

## 1. src/main.cpp

Setup order (`setup()` 990, `loop()` 1137): LittleFS init + smoke (~1000) → `NvsStore::begin()`, `loadAllToGlobals()` (~1008) → `gGen.begin(PIN_CKP_OUT, PIN_CAM1_OUT, PIN_CAM2_OUT)` (1027; pins 70-73) → `sweepInit(&gGen)` (1043) → `capRX.begin` (~1049) → `ui_init(on_ui_rpm, on_ui_pattern, on_ui_run, on_ui_invert)` (~1053) → `gCtrlQ = xQueueCreate(16, sizeof(CtrlMsg))`, managerTask (1058-1068) → restore pattern from `g_pattern_key`, fallback builtin 0, `applyChecked` (1070-1090) → `sweepSet` (~1092) → `setInverted`, `gGen.start()`, `gRunning = gGen.isRunning()` (1107-1112) → `serialCliBegin()` (~1117) → `wifiLinkInit(&gWifiHooks)` (~1127) → `ui_update_*` (~1130-1135).
`loop()` (Arduino loopTask): `ui_task_handler()`, `capRX.fetch`, `serialCliPoll()`, `vTaskDelay(10ms)`.

| Task | Core | Prio | Stack | Site |
|---|---|---|---|---|
| managerTask | 1 | 3 | 8192 | main.cpp:1062 |
| sweepTask | 1 | 2 | 4096 | SweepCompression.cpp:249 |
| wifi_link | 0 | 1 | 8192 | wifi_link.cpp:524 |
| loopTask (LVGL, serial CLI) | Arduino default | — | — | main.cpp:1137 |

Queue consumer `managerTask` (512; `xQueueReceive` ~522, 100 ms):

| MsgType | Line | Handling |
|---|---|---|
| MSG_SET_RPM | 534 | `gGen.setRpm`; `sweepSetBaseRpm`; `NvsStore::setRpmDebounced` (540-542); `g_rpm` |
| MSG_SET_PATTERN | 562 | `builtinByIndex` → `applyChecked`; `setPatternKey` (577) |
| MSG_START | 590 | `gGen.start()`, `gRunning = true` |
| MSG_STOP | 602 | `gGen.stop()`, `gRunning = false` |
| MSG_SET_INVERT | 614 | `setInverted`; `setInvertMask` (619) |
| MSG_SELECT_BUILTIN | 628 | `applyPatternRef`; `setPatternKey` (642) |
| MSG_SELECT_NAMED | 655 | `findByKey`; `setPatternKey` (669) |
| MSG_LOAD_DSL | 692 | `dslCompile`; `registerUserPattern("scratch_dsl")`; `gActivePattern` (709) |
| MSG_LOAD_TABLE | 726 | raw table `applyChecked`; `gActivePattern = nullptr` |
| MSG_SET_SWEEP | 746 | `sweepSet`; `NvsStore::setSweep` (759) |
| MSG_CAPTURE_START | 765 | capture start |
| MSG_CAPTURE_STOP | 775 | `captureFetchPattern`; `registerUserPattern` |
| MSG_SAVE_USER | 796 | `PatternStorage::saveDsl` (808, 822) |
| MSG_STATUS | 830 | `printStatLine` |
| MSG_DEBUG_STALL | 836 | STALLTEST |
| MSG_DEBUG_ISRCOST | 844 | `runIsrCost` |

Post-switch each pass: stall detector (855; on stall `gRunning=false` 865, `ui_update_running(false)`); `NvsStore::tickRpmDebounce()` (891); `captureLoopbackTick(g_rpm)` (897) → `g_loopback_error`.

Helpers: `sendCtrlMsg` 196 (xQueueSend timeout 0, drop counter); `on_ui_rpm/pattern/run/invert` 210/220/232/241; `uiClearError` 260; `clearFaultStop` 276; `builtinIndexOf` 290; `isPreCommitRefusal` 301; `applyChecked` 321; `applyPatternRef` 351; `reportHealthEvent` 389; `printStatLine` 443; `runIsrCost` 481; `publish_dsl_error` 185; `cleanupScratchDsl` 176.

Globals: `gCtrlQ`, `gGen` (TableCkpGenerator), `capRX`, `gCfg`, `gPatternIdx`, `gRunning` (142, volatile bool; writers: setup 1112, manager 592/604/865, applyChecked), `gInverted` 143, `gActivePattern` 144, NvsStore mirror globals, `g_loopback_error`, `g_dsl_error`, `s_stall_active`, `s_stall_count`.

## 2. lib/ui_lvgl/ui_lvgl.cpp

UI → commands: callbacks `s_on_rpm/pattern/run/invert` (961, 988, 817/827, 1025) set by `ui_init` → `on_ui_*` → `sendCtrlMsg`. **Direct `xQueueSend(gCtrlQ)`** for sweep (1757, 1762) and DSL apply `cb_send_dsl` (3142-3144, malloc'd payload) — bypasses the drop counter.

External calls: PatternLibrary `builtinCount` (1454), `builtinByIndex` (1461, 1864), `friendlyName` (1464); `sweepCurrentRpm` (926, 1740); PatternStorage.h and NvsStore.h included but not called; weak hooks `ui_get_active_pattern_for_wave` (1859, weak default 1863), `ui_get_edge_counter` (1874, weak default 0) — confirm strong definitions in main.cpp (main.cpp:153, 156 per the other scout); `g_dsl_error` extern (224, polled 3125); `g_loopback_error` polled by LVGL timer.

Public API `ui_lvgl.h`: `ui_init` 31, `ui_is_ready` 34, `ui_update_rpm` 37, `ui_update_pattern` 38, `ui_update_running` 39, `ui_update_inverted` 40, `ui_show_error` 41, `ui_update_channels` 46, `ui_update_link` 55, `ui_task_handler` 58. Callback typedefs 24-27. `on_sweep_back`/`on_sweep_stop` (1715-1728) call `ui_force_output_off`.

## 3. NVS save triggers

| Trigger | Task | Site | Write |
|---|---|---|---|
| RPM (debounced 750 ms, NvsStore.h:84) | manager | main.cpp:542, flushed 891 | rpm |
| Pattern select | manager | main.cpp:577, 642, 669 | pattern_key |
| Invert | manager | main.cpp:619 | invert_mask |
| Sweep | manager | main.cpp:759 | sweep_* |
| Save-all | **loopTask (serial CLI)** | serial_cli.cpp:313 `saveAllFromGlobals` | all |
| Save user pattern | manager | main.cpp:808, 822 | LittleFS, not NVS |

`NvsStore::setRpm` (NvsStore.cpp:321) has no direct caller. `saveAllFromGlobals` at NvsStore.cpp:447.

## 4. wifi_link.cpp

One task `wifiLinkTask` (444; created 524; core 0, prio 1, 8192). Inbound NDJSON → `cmd_dispatch(s_line, socketEmit)` (405). Telemetry ~8 Hz (`kTelPeriodMs` 125, :51). `cmd_dispatch.cpp` calls `sendCtrlMsg` (144, 151, 282, 329); builtin select 233, named 245. State read via `WifiLinkTelemetry` hooks (wifi_link.h:29-37: gRunning, sweepCurrentRpm, g_rpm, gActivePattern, gInverted, edge counter), wired main.cpp:935-970. Calls `ui_update_link` (183). Catalog `cmd_emit_catalog` (cmd_dispatch.cpp:178).

## 5. Dropdown (follow-up #9)

`rebuild_pattern_dropdown_options` (ui_lvgl.cpp:1440; called 607, 1529) iterates `builtinCount`/`builtinByIndex` only; 4 categories via `category_for_pattern` (1318). User patterns (scratch_dsl, captured, saved) are registered in PatternLibrary but never listed. Fix needs iteration over user patterns too — a behaviour change.

## Cross-cutting

- Two UI→queue paths; the dispatcher should own both.
- Manager-written, cross-task-read state (AppState candidates): gRunning, gInverted, gActivePattern, g_rpm, g_pattern_key, g_dsl_error, g_loopback_error, stall count.
- Serial save-all writes NVS from loopTask, not the manager: a second NVS writer task.
