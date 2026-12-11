# Graph Report - /home/mfares/0.Projects/0.Signal_Generator  (2026-07-24)

## Corpus Check
- 83 files · ~102,041 words
- Verdict: corpus is large enough that graph structure adds value.

## Summary
- 1035 nodes · 1984 edges · 67 communities (61 shown, 6 thin omitted)
- Extraction: 95% EXTRACTED · 5% INFERRED · 0% AMBIGUOUS · INFERRED: 106 edges (avg confidence: 0.8)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `fa5cc3e2`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- test_dsl_lexer.cpp
- wifi_link.cpp
- TableCkpGenerator
- ui_lvgl.cpp
- DiscoveryManager
- main.cpp
- NdjsonProtocol
- SignalGen Companion — Android App
- ConnectionViewModel
- NdjsonProtocolTest
- lv_event_t
- NvsStore.cpp
- test_dsl_compiler.cpp
- lv_obj_t
- DeviceRepository
- test_dsl_validator.cpp
- WheelDef
- EdgePulseCapture
- TcpClient
- DslModel.kt
- BuilderState
- CustomBuilderScreen.kt
- CbParams
- DslCompiler
- ESP32-S3 Crankshaft Signal Generator — Architectural Overview
- WaveformMath
- SweepCompression.cpp
- cb_render_step5
- managerTask
- IGenerator
- InteractiveWaveform.kt
- update_status_pill
- serial_cli.cpp
- MainActivity
- PatternStorage.cpp
- DeviceState
- Compiler.cpp
- PatternLibrary.cpp
- HomeScreen
- PatternRef
- cb_draw_waveform
- open_comp_panel
- dependencies
- ConnectionScreen
- ui_init
- test_pattern_migration.cpp
- SignalConfig
- CaptureState
- SettingsStore
- validate
- Validator.h
- builtin_tables_generated.h
- KpField
- ui_init
- UserSlot
- littleFsSmokeTest
- my_disp_flush
- my_touchpad_read
- build.sh
- requirements

## God Nodes (most connected - your core abstractions)
1. `ESP32-S3 Crankshaft Signal Generator — Architectural Overview` - 53 edges
2. `TableCkpGenerator` - 43 edges
3. `NdjsonProtocol` - 35 edges
4. `BuilderState` - 32 edges
5. `ConnectionViewModel` - 32 edges
6. `DeviceRepository` - 30 edges
7. `NdjsonProtocolTest` - 26 edges
8. `PatternRef` - 25 edges
9. `DslCompiler` - 22 edges
10. `managerTask()` - 21 edges

## Surprising Connections (you probably didn't know these)
- `ESP32-S3 Crankshaft Signal Generator — Architectural Overview` --references--> `_cycle_start_us`  [EXTRACTED]
  _0.Overview-Diagram/architecture_diagram.md → lib/ckp_gen/TableCkpGenerator.h
- `ESP32-S3 Crankshaft Signal Generator — Architectural Overview` --references--> `_cycle_duration_us`  [EXTRACTED]
  _0.Overview-Diagram/architecture_diagram.md → lib/ckp_gen/TableCkpGenerator.h
- `ESP32-S3 Crankshaft Signal Generator — Architectural Overview` --references--> `_playback_buffer`  [EXTRACTED]
  _0.Overview-Diagram/architecture_diagram.md → lib/ckp_gen/TableCkpGenerator.h
- `ESP32-S3 Crankshaft Signal Generator — Architectural Overview` --references--> `setRpmDebounced()`  [EXTRACTED]
  _0.Overview-Diagram/architecture_diagram.md → lib/sweep_compression/NvsStore.cpp
- `ESP32-S3 Crankshaft Signal Generator — Architectural Overview` --references--> `captureFetchPattern()`  [EXTRACTED]
  _0.Overview-Diagram/architecture_diagram.md → lib/ckp_capture/CaptureRecorder.cpp

## Import Cycles
- None detected.

## Communities (67 total, 6 thin omitted)

### Community 0 - "test_dsl_lexer.cpp"
Cohesion: 0.07
Nodes (41): isAsciiDigit(), isAsciiWhitespace(), isRunSuffix(), isTypeLetter(), Lexer, eof_seen_, err_msg_, error_ (+33 more)

### Community 1 - "wifi_link.cpp"
Cohesion: 0.09
Nodes (38): arduino_event_id_t, arduino_event_info_t, ack(), cmd_dispatch(), cmd_emit_catalog(), MsgType, emitPatRow(), enqName() (+30 more)

### Community 2 - "TableCkpGenerator"
Cohesion: 0.06
Nodes (43): dedic_gpio_bundle_handle_t, gptimer_alarm_event_data_t, gptimer_handle_t, GenError, gptimer_handle_t, isValidEsp32S3OutputPin(), TableCkpGenerator, apply (+35 more)

### Community 3 - "ui_lvgl.cpp"
Cohesion: 0.08
Nodes (35): apply_channel_leds(), apply_pending_updates(), build_home_tab(), category_for_pattern(), ci_lower(), ci_substr(), close_numeric_keypad(), fuzzy_score() (+27 more)

### Community 4 - "DiscoveryManager"
Cohesion: 0.08
Nodes (21): DiscoveredDevice, DiscoveryManager, Flow, ApState, BOUND, IDLE, LOST, REQUESTING (+13 more)

### Community 5 - "main.cpp"
Cohesion: 0.09
Nodes (22): CtrlMsg, ui_update_link(), wifiLinkInit(), bumpUiMsgDropCount(), GenError, genErrorString(), loop(), on_ui_invert() (+14 more)

### Community 6 - "NdjsonProtocol"
Cohesion: 0.11
Nodes (28): Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame, ForgetWifiFrame, HelloFrame (+20 more)

### Community 7 - "SignalGen Companion — Android App"
Cohesion: 0.08
Nodes (29): ConnPhase, CONNECTED, CONNECTING, DISCONNECTED, DISCOVERING, ERROR, PROVISIONING, Advanced (+21 more)

### Community 8 - "ConnectionViewModel"
Cohesion: 0.08
Nodes (4): ConnectionViewModel, DiscoveredDevice, StateFlow, AndroidViewModel

### Community 10 - "lv_event_t"
Cohesion: 0.12
Nodes (27): heap_caps_free(), cb_free_canvas(), cb_go(), close_comp_panel(), close_sweep_panel(), close_wave_panel(), on_cb_ang_add(), on_cb_ang_del() (+19 more)

### Community 11 - "NvsStore.cpp"
Cohesion: 0.17
Nodes (24): begin(), commitAndClose(), flushPendingRpm(), getCompression(), getInvertMask(), getPatternKey(), getRpm(), getSweep() (+16 more)

### Community 12 - "test_dsl_compiler.cpp"
Cohesion: 0.21
Nodes (21): dslCompile(), dslFree(), ProgramAst, expectedMsg(), fail(), freeProgramAst(), parse(), parseWheel() (+13 more)

### Community 13 - "lv_obj_t"
Cohesion: 0.18
Nodes (25): build_advanced_tab(), cb_addrow_btn(), cb_card(), cb_chip(), cb_del_btn(), cb_duty_row(), cb_has_cam(), cb_ledger() (+17 more)

### Community 14 - "DeviceRepository"
Cohesion: 0.15
Nodes (3): DeviceRepository, SharedFlow, StateFlow

### Community 15 - "test_dsl_validator.cpp"
Cohesion: 0.21
Nodes (20): failingRule(), main(), run_all(), test_ok_60_2_cam(), test_rule_10_empty_ast(), test_rule_11_source_too_long(), test_rule_12_duplicate_wheel(), test_rule_1_duplicate_pin() (+12 more)

### Community 16 - "WheelDef"
Cohesion: 0.11
Nodes (21): DslAngularEntry, degrees, DslRunEntry, suffix, value, vector, ProgramAst, wheels (+13 more)

### Community 17 - "EdgePulseCapture"
Cohesion: 0.12
Nodes (17): ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, begin (+9 more)

### Community 18 - "TcpClient"
Cohesion: 0.15
Nodes (9): SharedFlow, StateFlow, State, CONNECTED, CONNECTING, DISCONNECTED, TcpClient, Job (+1 more)

### Community 19 - "DslModel.kt"
Cohesion: 0.13
Nodes (13): ChannelSpec, defaultCam(), defaultCrank(), DslLimits, Rotation, CCW, CW, rotationOf() (+5 more)

### Community 21 - "CustomBuilderScreen.kt"
Cohesion: 0.24
Nodes (18): AddRowButton(), ApplyStep(), buildLanes(), ChannelsStep(), CharCounterRow(), CustomBuilderScreen(), gapWindows(), Modifier (+10 more)

### Community 22 - "CbParams"
Cohesion: 0.11
Nodes (19): CbSub, CbParams, ang, angN, d, n, runN, runs (+11 more)

### Community 23 - "DslCompiler"
Cohesion: 0.22
Nodes (5): CompiledStats, DslCompiler, ValidationError, ValidationResult, IntArray

### Community 24 - "ESP32-S3 Crankshaft Signal Generator — Architectural Overview"
Cohesion: 0.12
Nodes (14): 10. Complete Module Dependency Map, 11. Build Configuration & Conditional Compilation, 1. System-Level Architecture — Dual-Core Task Map, 2. Class Hierarchy & Interface Contract, 3. Boot & Initialization Sequence, 4. Message Queue Control Flow — The CtrlMsg Dispatch, 5. LVGL UI Architecture — Pages, Events & Cross-Core Sync, 6. DSL Compiler Pipeline (+6 more)

### Community 26 - "SweepCompression.cpp"
Cohesion: 0.32
Nodes (15): CompressionConfig, calculateCompressionModifier(), cfgLock(), cfgUnlock(), compressionSet(), currentCrankAngle(), nowUs(), sweepCompressionInit() (+7 more)

### Community 27 - "cb_render_step5"
Cohesion: 0.19
Nodes (16): cb_compile_ok(), cb_compiled_stats(), cb_emit_dsl(), cb_emit_wheel(), cb_enabled(), cb_gcd(), cb_label_of(), cb_lcm() (+8 more)

### Community 28 - "managerTask"
Cohesion: 0.20
Nodes (12): captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureLoopbackTick(), captureStart(), captureStop(), loopbackEnable(), applyPatternRef() (+4 more)

### Community 29 - "IGenerator"
Cohesion: 0.13
Nodes (10): GenError, IGenerator, apply, begin, getEdgeCounter, getInverted, setInverted, setRpm (+2 more)

### Community 30 - "InteractiveWaveform.kt"
Cohesion: 0.27
Nodes (12): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), ByteArray, Modifier, MeasurementPanel() (+4 more)

### Community 31 - "update_status_pill"
Cohesion: 0.21
Nodes (14): sweepCurrentRpm(), comp_arc_set_interactive(), on_comp_apply(), on_comp_live_tick(), on_comp_stop(), on_run_clicked(), on_sweep_apply(), on_sweep_live_tick() (+6 more)

### Community 32 - "serial_cli.cpp"
Cohesion: 0.31
Nodes (11): MsgType, dispatch_text(), emit_pattern_list(), enq(), enqComp(), enqName(), enqSweep(), legacy_opcode() (+3 more)

### Community 33 - "MainActivity"
Cohesion: 0.18
Nodes (6): MainActivity, SignalGenTheme(), WaveformColors, Bundle, Color, ComponentActivity

### Community 34 - "PatternStorage.cpp"
Cohesion: 0.32
Nodes (9): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), loadCompiledCache(), loadDsl(), saveCompiledCache(), saveDsl() (+1 more)

### Community 35 - "DeviceState"
Cohesion: 0.24
Nodes (7): DeviceState, LinkInfo, AdvancedScreen(), AppNav(), BottomBar(), ConnectionChip(), NavHostController

### Community 36 - "Compiler.cpp"
Cohesion: 0.33
Nodes (10): DslResult, canonicalizeBuffer(), ProgramAst, vector, dslCompileAst(), expandWheel(), gcd_u32(), heap_caps_malloc() (+2 more)

### Community 37 - "PatternLibrary.cpp"
Cohesion: 0.27
Nodes (6): findByKey(), findByLegacyIndex(), friendlyName(), key_equal(), registerUserPattern(), unregisterUser()

### Community 38 - "HomeScreen"
Cohesion: 0.38
Nodes (8): from(), PatternEntry, ScanResultEntry, ChannelLeds(), HomeScreen(), Modifier, PatternSelector(), RpmDial()

### Community 39 - "PatternRef"
Cohesion: 0.20
Nodes (10): PatternRef, channel_mask, degrees, name_key, rpm_scaler, slot_count, table, builtinByIndex() (+2 more)

### Community 40 - "cb_draw_waveform"
Cohesion: 0.36
Nodes (10): cb_draw_waveform(), cb_expand_wheel(), on_wave_pause(), on_wave_tick(), ui_get_edge_counter(), wave_clear(), wave_hfill(), wave_row() (+2 more)

### Community 41 - "open_comp_panel"
Cohesion: 0.29
Nodes (10): make_page_live_arc(), make_page_overlay(), make_status_pill(), make_value_box(), on_adv_row_comp(), on_adv_row_sweep(), on_adv_row_wave(), open_comp_panel() (+2 more)

### Community 42 - "dependencies"
Cohesion: 0.20
Nodes (9): opencode-antigravity-auth, opencode-gemini-auth, dependencies, opencode-antigravity-auth, opencode-gemini-auth, repomix, sub-agents-mcp, repomix (+1 more)

### Community 43 - "ConnectionScreen"
Cohesion: 0.47
Nodes (8): ConnectionScreen(), DiscoveryCard(), Modifier, ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard(), ConnectionUiState

### Community 44 - "ui_init"
Cohesion: 0.22
Nodes (9): build_custom_tab(), ui_on_invert_cb, ui_on_pattern_cb, ui_on_rpm_cb, ui_on_run_cb, create_main_screen(), init_styles(), pick_display_rotation() (+1 more)

### Community 45 - "test_pattern_migration.cpp"
Cohesion: 0.36
Nodes (6): main(), test_friendly_name_lookup(), test_legacy_index_out_of_range(), test_legacy_index_sixty_minus_two(), test_legacy_index_zero(), test_with_cam_channel_masks()

### Community 46 - "SignalConfig"
Cohesion: 0.25
Nodes (8): GapPosition, SignalConfig, gapLvl, gapPos, nMiss, nTeeth, pMiss, rpm

### Community 47 - "CaptureState"
Cohesion: 0.25
Nodes (8): CaptureState, armed, done, edges, levels, pin, target_revs, timestamps

### Community 49 - "SettingsStore"
Cohesion: 0.29
Nodes (3): Keys, Flow, SettingsStore

### Community 50 - "validate"
Cohesion: 0.48
Nodes (6): ProgramAst, expandedSlotCount(), mk(), sameWheel(), validate(), ValidationResult

### Community 51 - "Validator.h"
Cohesion: 0.29
Nodes (6): ProgramAst, ValidationResult, message, ok, rule, src_offset

### Community 52 - "builtin_tables_generated.h"
Cohesion: 0.40
Nodes (3): PatternFriendlyName, friendly, key

### Community 53 - "KpField"
Cohesion: 0.40
Nodes (5): KpField, max, min, name, out

### Community 54 - "ui_init"
Cohesion: 0.40
Nodes (5): ui_on_invert_cb, ui_on_pattern_cb, ui_on_rpm_cb, ui_on_run_cb, ui_init()

### Community 55 - "UserSlot"
Cohesion: 0.50
Nodes (4): UserSlot, key, ref, used

### Community 57 - "my_disp_flush"
Cohesion: 0.67
Nodes (3): my_disp_flush(), lv_area_t, lv_display_t

### Community 58 - "my_touchpad_read"
Cohesion: 0.67
Nodes (3): my_touchpad_read(), lv_indev_data_t, lv_indev_t

## Knowledge Gaps
- **164 isolated node(s):** `IDLE`, `REQUESTING`, `BOUND`, `UNAVAILABLE`, `LOST` (+159 more)
  These have ≤1 connection - possible missing edges or undocumented components.
- **6 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Cand` connect `SignalGen Companion — Android App` to `ui_lvgl.cpp`?**
  _High betweenness centrality (0.399) - this node is a cross-community bridge._
- **Why does `SignalGen Companion — Android App` connect `SignalGen Companion — Android App` to `DiscoveryManager`?**
  _High betweenness centrality (0.397) - this node is a cross-community bridge._
- **Are the 12 inferred relationships involving `BuilderState` (e.g. with `.angularSumMustMatchSpan()` and `.camPattern_720_doublesCrank_notCam()`) actually correct?**
  _`BuilderState` has 12 INFERRED edges - model-reasoned connections that need verification._
- **What connects `IDLE`, `REQUESTING`, `BOUND` to the rest of the system?**
  _164 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `test_dsl_lexer.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.07265306122448979 - nodes in this community are weakly interconnected._
- **Should `wifi_link.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.08599290780141844 - nodes in this community are weakly interconnected._
- **Should `TableCkpGenerator` be split into smaller, more focused modules?**
  _Cohesion score 0.05990338164251208 - nodes in this community are weakly interconnected._