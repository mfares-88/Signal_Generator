# Graph Report - Signal_Generator  (2026-12-14)

## Corpus Check
- 93 files · ~111,910 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 34 file(s) not represented in the graph (top: .xml 17, (none) 8, .properties 2)
- WARNING: 34 of 128 files seen (27%) have no supported extractor and are missing from this graph entirely. It may look complete while representing only part of the codebase.

## Summary
- 1438 nodes · 3083 edges · 73 communities (51 shown, 22 thin omitted)
- Extraction: 97% EXTRACTED · 3% INFERRED · 0% AMBIGUOUS · INFERRED: 100 edges (avg confidence: 0.85)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `0c607b04`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- C++ DSL Compiler
- Android DSL Compiler
- Control Queue Messages
- Pulse Capture
- DiscoveryManager
- Signal Configuration
- RPM Keypad UI
- ConnectionViewModel
- .encode
- NDJSON Protocol
- DSL Validator
- Device Repository
- LVGL Home UI
- Connection ViewModel
- Pattern Library
- NVS Storage
- TcpClient.kt
- ProvisioningManager
- CustomBuilderScreen.kt
- DeviceRepository
- Generated Tables
- 🏗️ ESP32-S3 Signal Generator — Architecture Overview
- test_measure_period.py
- Firmware Interfaces
- SweepCompression.cpp
- Generator State
- Android Cycle Plan
- Custom Builder UI
- InteractiveWaveform.kt
- Sweep Compression
- Cycle One Review
- Android Build Outcome
- Cycle Six Plan
- AppNav.kt
- Orchestration Skill
- PatternRef
- HomeScreen.kt
- GenError
- Device Discovery
- Android App Shell
- Pattern Storage
- UI Overhaul Outcome
- ui_init
- Android Home Screen
- Connection Screen
- Pattern Migration Tests
- TableCkpGenerator.cpp
- test_slot_period.cpp
- validate
- run_pipeline.sh
- stdint
- LVGL Initialization
- ApState
- test_builtin_tables_golden.cpp
- CompressionConfig
- Provisioning Credentials
- Gradle Wrapper
- requirements
- State
- .mcp.json
- pio_trust_proxy.sh
- README.md

## God Nodes (most connected - your core abstractions)
1. `TableCkpGenerator` - 50 edges
2. `NdjsonProtocol` - 40 edges
3. `BuilderState` - 39 edges
4. `ConnectionViewModel` - 36 edges
5. `DeviceRepository` - 34 edges
6. `NdjsonProtocolTest` - 26 edges
7. `DslCompiler` - 24 edges
8. `PatternRef` - 23 edges
9. `WheelDef` - 22 edges
10. `TcpClient` - 21 edges

## Surprising Connections (you probably didn't know these)
- `4.1 `lib/ckp_gen/` — The Signal Generator Engine` --references--> `TableCkpGenerator`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/ckp_gen/TableCkpGenerator.h
- `Format` --references--> `crc32()`  [INFERRED]
  contracts/fixtures/builtin_tables/README.md → test/test_builtin_tables_golden.cpp
- `4.7 `lib/ckp_capture/` — Signal Capture (Input Recording)` --references--> `captureFetchPattern()`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/ckp_capture/CaptureRecorder.cpp
- `managerTask()` --calls--> `captureLoopbackHasError()`  [INFERRED]
  src/main.cpp → lib/ckp_capture/CaptureRecorder.cpp
- `managerTask()` --calls--> `captureLoopbackTick()`  [INFERRED]
  src/main.cpp → lib/ckp_capture/CaptureRecorder.cpp

## Import Cycles
- None detected.

## Communities (73 total, 22 thin omitted)

### Community 0 - "C++ DSL Compiler"
Cohesion: 0.06
Nodes (51): DslTokenType, TOK_COLON, TOK_COMMA, TOK_EOF, TOK_ERROR, TOK_FRACTION, TOK_INT, TOK_INT_SUFFIXED (+43 more)

### Community 1 - "Android DSL Compiler"
Cohesion: 0.08
Nodes (40): ack(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow(), enqName(), enqVal(), findKey(), getId() (+32 more)

### Community 2 - "Control Queue Messages"
Cohesion: 0.06
Nodes (22): TableCkpGenerator, _bundle, _bundle_mask, _bundle_width, _cycle_duration_us, _cycle_start_us, _edge_counter, _initialized (+14 more)

### Community 3 - "Pulse Capture"
Cohesion: 0.07
Nodes (33): apply_channel_leds(), apply_pending_updates(), build_custom_tab(), build_home_tab(), category_for_pattern(), ci_lower(), ci_substr(), create_main_screen() (+25 more)

### Community 4 - "DiscoveryManager"
Cohesion: 0.08
Nodes (5): DiscoveryManager, DiscoveryListener, DiscoveredDevice, SettingsStore, Keys

### Community 5 - "Signal Configuration"
Cohesion: 0.10
Nodes (22): initLittleFS(), littleFsSmokeTest(), ui_update_link(), applyPatternRef(), bumpUiMsgDropCount(), cleanupScratchDsl(), genErrorString(), managerTask() (+14 more)

### Community 7 - "RPM Keypad UI"
Cohesion: 0.08
Nodes (22): ConnPhase, CONNECTED, CONNECTING, DISCONNECTED, DISCOVERING, ERROR, PROVISIONING, build.sh script (+14 more)

### Community 8 - "ConnectionViewModel"
Cohesion: 0.15
Nodes (6): PatternEntry, ScanResultEntry, DeviceState, ConnectionViewModel, DiscoveredDevice, ServiceLocator

### Community 9 - ".encode"
Cohesion: 0.11
Nodes (28): NdjsonProtocol, Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame, ForgetWifiFrame (+20 more)

### Community 10 - "NDJSON Protocol"
Cohesion: 0.09
Nodes (34): TableCkpGenerator::TableCkpGenerator(), heap_caps_free(), cb_free_canvas(), cb_go(), close_comp_panel(), close_numeric_keypad(), close_sweep_panel(), close_wave_panel() (+26 more)

### Community 11 - "DSL Validator"
Cohesion: 0.16
Nodes (22): begin(), commitAndClose(), flushPendingRpm(), getCompression(), getInvertMask(), getPatternKey(), getRpm(), getSweep() (+14 more)

### Community 12 - "Device Repository"
Cohesion: 0.20
Nodes (19): dslFree(), expectedMsg(), fail(), freeProgramAst(), parse(), parseWheel(), countBitSet(), main() (+11 more)

### Community 13 - "LVGL Home UI"
Cohesion: 0.18
Nodes (23): build_advanced_tab(), cb_addrow_btn(), cb_card(), cb_chip(), cb_del_btn(), cb_duty_row(), cb_has_cam(), cb_ledger() (+15 more)

### Community 15 - "Connection ViewModel"
Cohesion: 0.21
Nodes (20): failingRule(), main(), run_all(), test_ok_60_2_cam(), test_rule_10_empty_ast(), test_rule_11_source_too_long(), test_rule_12_duplicate_wheel(), test_rule_1_duplicate_pin() (+12 more)

### Community 16 - "Pattern Library"
Cohesion: 0.08
Nodes (27): DslAngularEntry, degrees, DslRunEntry, suffix, value, ProgramAst, wheels, Rotation (+19 more)

### Community 17 - "NVS Storage"
Cohesion: 0.10
Nodes (14): ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, _lastLevel (+6 more)

### Community 20 - "CustomBuilderScreen.kt"
Cohesion: 0.07
Nodes (33): DslCompiler, CompiledStats, ValidationError, ValidationResult, BuilderState, ChannelSpec, DslLimits, Rotation (+25 more)

### Community 22 - "Generated Tables"
Cohesion: 0.09
Nodes (22): CbParams, ang, angN, d, n, runN, runs, teeth (+14 more)

### Community 23 - "🏗️ ESP32-S3 Signal Generator — Architecture Overview"
Cohesion: 0.10
Nodes (20): 10. Key Concepts Glossary, 1. The Big Picture — What Does This Project Do?, 2. Top-Level System Diagram, 3. The Command Queue — The Heart of the System, 4.1 `lib/ckp_gen/` — The Signal Generator Engine, 4.2 `lib/patterns/` — The Pattern Library, 4.3 `lib/dsl/` — The Custom Pattern Language, 4.4 `lib/sweep_compression/` — RPM Sweep & Engine Compression Simulation (+12 more)

### Community 24 - "test_measure_period.py"
Cohesion: 0.10
Nodes (18): build_parser(), find_rising_edges(), g(), InputError, main(), parse_number(), read_capture(), unit_of() (+10 more)

### Community 26 - "SweepCompression.cpp"
Cohesion: 0.14
Nodes (23): calculateCompressionModifier(), cfgLock(), cfgUnlock(), compressionSet(), currentCrankAngle(), nowUs(), sweepCompressionInit(), sweepCompressionTask() (+15 more)

### Community 27 - "Generator State"
Cohesion: 0.23
Nodes (14): cb_compile_ok(), cb_compiled_stats(), cb_emit_dsl(), cb_emit_wheel(), cb_enabled(), cb_gcd(), cb_label_of(), cb_lcm() (+6 more)

### Community 28 - "Android Cycle Plan"
Cohesion: 0.18
Nodes (8): 4.7 `lib/ckp_capture/` — Signal Capture (Input Recording), captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureLoopbackTick(), captureStart(), captureStop(), loopbackEnable()

### Community 30 - "InteractiveWaveform.kt"
Cohesion: 0.09
Nodes (9): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), MeasureRow(), slotToX(), WaveformLane (+1 more)

### Community 31 - "Sweep Compression"
Cohesion: 0.19
Nodes (14): sweepCurrentRpm(), comp_arc_set_interactive(), on_cb_apply_start(), on_cb_status_tick(), on_comp_apply(), on_comp_live_tick(), on_comp_stop(), on_sweep_apply() (+6 more)

### Community 32 - "Cycle One Review"
Cohesion: 0.27
Nodes (12): dispatch_text(), emit_pattern_list(), enq(), enqComp(), enqName(), enqSweep(), legacy_opcode(), reset_line() (+4 more)

### Community 33 - "Android Build Outcome"
Cohesion: 0.12
Nodes (3): MainActivity, SignalGenTheme(), WaveformColors

### Community 34 - "Cycle Six Plan"
Cohesion: 0.32
Nodes (9): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), loadCompiledCache(), loadDsl(), saveCompiledCache(), saveDsl() (+1 more)

### Community 35 - "AppNav.kt"
Cohesion: 0.06
Nodes (9): AdvancedScreen(), AppNav(), BottomBar(), ConnectionChip(), Dest, Advanced, Connection, Custom (+1 more)

### Community 36 - "Orchestration Skill"
Cohesion: 0.20
Nodes (9): isValidEsp32S3OutputPin(), canonicalizeBuffer(), dslCompile(), dslCompileAst(), expandWheel(), gcd_u32(), heap_caps_malloc(), lcm_u32() (+1 more)

### Community 37 - "PatternRef"
Cohesion: 0.12
Nodes (20): PatternRef, channel_mask, degrees, name_key, rpm_scaler, slot_count, table, builtinByIndex() (+12 more)

### Community 38 - "HomeScreen.kt"
Cohesion: 0.12
Nodes (4): ChannelLeds(), HomeScreen(), PatternSelector(), RpmDial()

### Community 39 - "GenError"
Cohesion: 0.18
Nodes (9): GenError, BAD_RPM, BAD_SLOT_COUNT, BUFFER_OVERFLOW, GPIO_FAIL, NO_TABLE, NOT_INITIALIZED, OK (+1 more)

### Community 40 - "Device Discovery"
Cohesion: 0.36
Nodes (9): cb_draw_waveform(), cb_expand_wheel(), on_wave_pause(), on_wave_tick(), ui_get_edge_counter(), wave_clear(), wave_hfill(), wave_row() (+1 more)

### Community 41 - "Android App Shell"
Cohesion: 0.29
Nodes (10): make_page_live_arc(), make_page_overlay(), make_status_pill(), make_value_box(), on_adv_row_comp(), on_adv_row_sweep(), on_adv_row_wave(), open_comp_panel() (+2 more)

### Community 42 - "Pattern Storage"
Cohesion: 0.29
Nodes (9): dependencies, opencode-antigravity-auth@^1.3.0, opencode-gemini-auth@^1.3.7, repomix@^1.15.0, sub-agents-mcp@^0.5.1, opencode-antigravity-auth, opencode-gemini-auth, repomix (+1 more)

### Community 43 - "UI Overhaul Outcome"
Cohesion: 0.47
Nodes (7): ConnectionScreen(), DiscoveryCard(), ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard(), ConnectionUiState

### Community 44 - "ui_init"
Cohesion: 0.53
Nodes (6): ui_init(), ui_init(), ui_on_invert_cb, ui_on_pattern_cb, ui_on_rpm_cb, ui_on_run_cb

### Community 45 - "Android Home Screen"
Cohesion: 0.17
Nodes (6): main(), test_friendly_name_lookup(), test_legacy_index_out_of_range(), test_legacy_index_sixty_minus_two(), test_legacy_index_zero(), test_with_cam_channel_masks()

### Community 46 - "Connection Screen"
Cohesion: 0.20
Nodes (10): GapPosition, GAP_AT_END, GAP_AT_START, SignalConfig, gapLvl, gapPos, nMiss, nTeeth (+2 more)

### Community 47 - "Pattern Migration Tests"
Cohesion: 0.25
Nodes (8): CaptureState, armed, done, edges, levels, pin, target_revs, timestamps

### Community 48 - "TableCkpGenerator.cpp"
Cohesion: 0.12
Nodes (7): TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::getReverse(), TableCkpGenerator::start(), TableCkpGenerator::stop()

### Community 49 - "test_slot_period.cpp"
Cohesion: 0.13
Nodes (21): minTicks(), ticksPerSlot(), absDiff(), checkPoint(), HzVec, deg, hz, rpm (+13 more)

### Community 50 - "validate"
Cohesion: 0.19
Nodes (10): expandedSlotCount(), mk(), ProgramAst, sameWheel(), validate(), ValidationResult, message, ok (+2 more)

### Community 51 - "run_pipeline.sh"
Cohesion: 0.26
Nodes (17): board_build(), c_stop(), emit_line(), first_line_fixed(), first_line_re(), hash_stream(), last_nonempty(), pio_fail_msg() (+9 more)

### Community 52 - "stdint"
Cohesion: 0.16
Nodes (3): PatternFriendlyName, friendly, key

### Community 53 - "LVGL Initialization"
Cohesion: 0.40
Nodes (5): KpField, max, min, name, out

### Community 54 - "ApState"
Cohesion: 0.33
Nodes (6): ApState, BOUND, IDLE, LOST, REQUESTING, UNAVAILABLE

### Community 55 - "test_builtin_tables_golden.cpp"
Cohesion: 0.20
Nodes (12): builtin_tables fixture, Check and regenerate, Format, Rule, crc32(), fmt(), keyChars(), legacyIndexOf() (+4 more)

### Community 56 - "CompressionConfig"
Cohesion: 0.13
Nodes (14): CompressionConfig, custom_curve_256, cyl, dynamic, enabled, offset_deg, peak, rpm_thresh (+6 more)

### Community 67 - "State"
Cohesion: 0.50
Nodes (4): State, CONNECTED, CONNECTING, DISCONNECTED

## Knowledge Gaps
- **203 isolated node(s):** `_pin_crank`, `_pin_cam1`, `_pin_cam2`, `_bundle_width`, `_bundle_mask` (+198 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 467 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **22 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `ConnectionViewModel` connect `ConnectionViewModel` to `AppNav.kt`, `DiscoveryManager`, `UI Overhaul Outcome`, `Protocol Tests`, `ProvisioningManager`, `DeviceRepository`, `.hello`?**
  _High betweenness centrality (0.106) - this node is a cross-community bridge._
- **What connects `_pin_crank`, `_pin_cam1`, `_pin_cam2` to the rest of the system?**
  _203 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `C++ DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.05673076923076923 - nodes in this community are weakly interconnected._
- **Why does `DeviceState` connect `ConnectionViewModel` to `AppNav.kt`, `AdvancedScreen.kt`, `HomeScreen.kt`, `.encode`, `UI Overhaul Outcome`, `DeviceRepository`?**
  _High betweenness centrality (0.084) - this node is a cross-community bridge._
- **Should `Android DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.07547169811320754 - nodes in this community are weakly interconnected._
- **Why does `CustomBuilderScreen()` connect `CustomBuilderScreen.kt` to `AppNav.kt`, `AdvancedScreen.kt`?**
  _High betweenness centrality (0.076) - this node is a cross-community bridge._
- **Should `Control Queue Messages` be split into smaller, more focused modules?**
  _Cohesion score 0.06060606060606061 - nodes in this community are weakly interconnected._