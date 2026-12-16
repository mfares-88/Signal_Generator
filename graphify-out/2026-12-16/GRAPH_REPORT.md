# Graph Report - Signal_Generator  (2026-12-15)

## Corpus Check
- 123 files · ~154,902 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 34 file(s) not represented in the graph (top: .xml 17, (none) 8, .properties 2)
- WARNING: 34 of 158 files seen (22%) have no supported extractor and are missing from this graph entirely. It may look complete while representing only part of the codebase.

## Summary
- 1992 nodes · 4718 edges · 85 communities (65 shown, 20 thin omitted)
- Extraction: 91% EXTRACTED · 9% INFERRED · 0% AMBIGUOUS · INFERRED: 437 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `516860a1`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- C++ DSL Compiler
- Android DSL Compiler
- Control Queue Messages
- Pulse Capture
- DiscoveryManager
- Signal Configuration
- AdvancedScreen.kt
- RPM Keypad UI
- ConnectionViewModel
- .encode
- NDJSON Protocol
- DSL Validator
- Device Repository
- LVGL Home UI
- Protocol Tests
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
- reference_model.py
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
- test_sig_table_events.cpp
- ui_init
- Android Home Screen
- Connection Screen
- test_sig_vr.cpp
- TableCkpGenerator.cpp
- test_slot_period.cpp
- validate
- run_pipeline.sh
- stdint
- LVGL Initialization
- Profile
- test_sig_compile.cpp
- CompressionConfig
- test_sig_model.cpp
- Gradle Wrapper
- CustomBuilderScreen.kt
- sig_golden_profiles.h
- Status
- requirements
- State
- .mcp.json
- pio_trust_proxy.sh
- README.md
- string
- compileProfile
- randomProfile
- cmd_dispatch.cpp
- Sensor
- SignalGenTheme.kt
- CompileRow
- VrRow
- 4. ESP32 Firmware — Library-by-Library Breakdown
- ui_get_active_pattern_for_wave

## God Nodes (most connected - your core abstractions)
1. `Profile` - 58 edges
2. `Status` - 52 edges
3. `TableCkpGenerator` - 50 edges
4. `NdjsonProtocol` - 40 edges
5. `BuilderState` - 39 edges
6. `selfcheck()` - 36 edges
7. `ConnectionViewModel` - 36 edges
8. `DeviceRepository` - 34 edges
9. `NdjsonProtocolTest` - 26 edges
10. `validateProfile()` - 24 edges

## Surprising Connections (you probably didn't know these)
- `4.1 `lib/ckp_gen/` — The Signal Generator Engine` --references--> `TableCkpGenerator`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/ckp_gen/TableCkpGenerator.h
- `6.6 Profile compiler (`core/sig_compile/Compile.h`)` --references--> `compileWorkBound()`  [INFERRED]
  contracts/signal_model/README.md → core/sig_compile/Compile.cpp
- `6.3 Event-list functions (`core/sig_compile/Events.h`)` --references--> `compileProfile()`  [INFERRED]
  contracts/signal_model/README.md → core/sig_compile/Compile.cpp
- `6.5 Level functions — what each mode means` --references--> `tableToEvents()`  [INFERRED]
  contracts/signal_model/README.md → core/sig_compile/Events.cpp
- `6.6 Profile compiler (`core/sig_compile/Compile.h`)` --references--> `addVrLines()`  [INFERRED]
  contracts/signal_model/README.md → core/sig_compile/Events.cpp

## Import Cycles
- None detected.

## Communities (85 total, 20 thin omitted)

### Community 0 - "C++ DSL Compiler"
Cohesion: 0.06
Nodes (51): DslTokenType, TOK_COLON, TOK_COMMA, TOK_EOF, TOK_ERROR, TOK_FRACTION, TOK_INT, TOK_INT_SUFFIXED (+43 more)

### Community 1 - "Android DSL Compiler"
Cohesion: 0.05
Nodes (33): SettingsStore, Keys, cmd_emit_catalog(), emitPatRow(), acceptClient(), beginStaJoin(), buildAndSendTelemetry(), deriveApIdentity() (+25 more)

### Community 2 - "Control Queue Messages"
Cohesion: 0.06
Nodes (22): TableCkpGenerator, _bundle, _bundle_mask, _bundle_width, _cycle_duration_us, _cycle_start_us, _edge_counter, _initialized (+14 more)

### Community 3 - "Pulse Capture"
Cohesion: 0.07
Nodes (26): apply_channel_leds(), apply_pending_updates(), build_home_tab(), category_for_pattern(), cb_gcd(), cb_lcm(), ci_lower(), ci_substr() (+18 more)

### Community 4 - "DiscoveryManager"
Cohesion: 0.13
Nodes (3): DiscoveryManager, DiscoveryListener, DiscoveredDevice

### Community 5 - "Signal Configuration"
Cohesion: 0.10
Nodes (23): initLittleFS(), littleFsSmokeTest(), ui_update_link(), applyPatternRef(), bumpUiMsgDropCount(), cleanupScratchDsl(), genErrorString(), loop() (+15 more)

### Community 6 - "AdvancedScreen.kt"
Cohesion: 0.08
Nodes (9): DeviceState, AdvancedScreen(), ConnectionScreen(), DiscoveryCard(), ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard() (+1 more)

### Community 7 - "RPM Keypad UI"
Cohesion: 0.08
Nodes (22): ConnPhase, CONNECTED, CONNECTING, DISCONNECTED, DISCOVERING, ERROR, PROVISIONING, build.sh script (+14 more)

### Community 9 - ".encode"
Cohesion: 0.11
Nodes (28): NdjsonProtocol, Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame, ForgetWifiFrame (+20 more)

### Community 10 - "NDJSON Protocol"
Cohesion: 0.10
Nodes (32): cb_free_canvas(), cb_go(), close_comp_panel(), close_numeric_keypad(), close_sweep_panel(), close_wave_panel(), kb_hide(), keypad_update_display() (+24 more)

### Community 11 - "DSL Validator"
Cohesion: 0.16
Nodes (22): begin(), commitAndClose(), flushPendingRpm(), getCompression(), getInvertMask(), getPatternKey(), getRpm(), getSweep() (+14 more)

### Community 12 - "Device Repository"
Cohesion: 0.16
Nodes (26): dslCompile(), dslFree(), expectedMsg(), fail(), freeProgramAst(), parse(), parseWheel(), countBitSet() (+18 more)

### Community 13 - "LVGL Home UI"
Cohesion: 0.17
Nodes (25): build_advanced_tab(), build_custom_tab(), cb_addrow_btn(), cb_card(), cb_chip(), cb_del_btn(), cb_duty_row(), cb_has_cam() (+17 more)

### Community 15 - "Connection ViewModel"
Cohesion: 0.21
Nodes (20): failingRule(), main(), run_all(), test_ok_60_2_cam(), test_rule_10_empty_ast(), test_rule_11_source_too_long(), test_rule_12_duplicate_wheel(), test_rule_1_duplicate_pin() (+12 more)

### Community 16 - "Pattern Library"
Cohesion: 0.08
Nodes (27): DslAngularEntry, degrees, DslRunEntry, suffix, value, ProgramAst, wheels, Rotation (+19 more)

### Community 17 - "NVS Storage"
Cohesion: 0.11
Nodes (14): ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, _lastLevel (+6 more)

### Community 19 - "ProvisioningManager"
Cohesion: 0.07
Nodes (8): ProvisioningManager, ApState, BOUND, IDLE, LOST, REQUESTING, UNAVAILABLE, NetworkCallback

### Community 20 - "CustomBuilderScreen.kt"
Cohesion: 0.09
Nodes (16): DslCompiler, CompiledStats, ValidationError, ValidationResult, BuilderState, ChannelSpec, Rotation, CCW (+8 more)

### Community 22 - "Generated Tables"
Cohesion: 0.09
Nodes (22): CbParams, ang, angN, d, n, runN, runs, teeth (+14 more)

### Community 23 - "🏗️ ESP32-S3 Signal Generator — Architecture Overview"
Cohesion: 0.14
Nodes (13): 10. Key Concepts Glossary, 1. The Big Picture — What Does This Project Do?, 2. Top-Level System Diagram, 3. The Command Queue — The Heart of the System, 5. Android App — Beginner's Guide, 6. Threading Model — Who Runs Where?, 7. Data Flow — "User Changes RPM" End-to-End, 8. Storage Architecture (+5 more)

### Community 24 - "test_measure_period.py"
Cohesion: 0.06
Nodes (35): check_includes_resolve(), check_sections(), _const_ok(), first_line(), line_of(), main(), p10(), p9_inline_extern() (+27 more)

### Community 25 - "reference_model.py"
Cohesion: 0.05
Nodes (57): builtin_events fixture, Emit and check, Format, Rule, Emit and check, Format, profile_records fixture, Rule (+49 more)

### Community 26 - "SweepCompression.cpp"
Cohesion: 0.14
Nodes (23): calculateCompressionModifier(), cfgLock(), cfgUnlock(), compressionSet(), currentCrankAngle(), nowUs(), sweepCompressionInit(), sweepCompressionTask() (+15 more)

### Community 27 - "Generator State"
Cohesion: 0.29
Nodes (12): cb_compile_ok(), cb_compiled_stats(), cb_emit_dsl(), cb_emit_wheel(), cb_enabled(), cb_label_of(), cb_pin_of(), cb_render_step5() (+4 more)

### Community 28 - "Android Cycle Plan"
Cohesion: 0.10
Nodes (16): 4.7 `lib/ckp_capture/` — Signal Capture (Input Recording), captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureLoopbackTick(), captureStart(), CaptureState, armed (+8 more)

### Community 30 - "InteractiveWaveform.kt"
Cohesion: 0.07
Nodes (11): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), MeasurementPanel(), MeasureRow(), slotToX() (+3 more)

### Community 31 - "Sweep Compression"
Cohesion: 0.19
Nodes (14): sweepCurrentRpm(), comp_arc_set_interactive(), on_cb_apply_start(), on_cb_status_tick(), on_comp_apply(), on_comp_live_tick(), on_comp_stop(), on_sweep_apply() (+6 more)

### Community 32 - "Cycle One Review"
Cohesion: 0.31
Nodes (10): dispatch_text(), emit_pattern_list(), enq(), enqComp(), enqName(), enqSweep(), legacy_opcode(), reset_line() (+2 more)

### Community 34 - "Cycle Six Plan"
Cohesion: 0.22
Nodes (9): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), loadCompiledCache(), loadDsl(), saveCompiledCache(), saveDsl() (+1 more)

### Community 35 - "AppNav.kt"
Cohesion: 0.06
Nodes (8): AppNav(), BottomBar(), ConnectionChip(), Dest, Advanced, Connection, Custom, Home

### Community 36 - "Orchestration Skill"
Cohesion: 0.26
Nodes (9): TableCkpGenerator::TableCkpGenerator(), canonicalizeBuffer(), dslCompileAst(), expandWheel(), gcd_u32(), heap_caps_free(), heap_caps_malloc(), lcm_u32() (+1 more)

### Community 37 - "PatternRef"
Cohesion: 0.07
Nodes (32): builtin_tables fixture, Check and regenerate, Format, Rule, PatternRef, channel_mask, degrees, name_key (+24 more)

### Community 38 - "HomeScreen.kt"
Cohesion: 0.09
Nodes (5): PatternEntry, ChannelLeds(), HomeScreen(), PatternSelector(), RpmDial()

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

### Community 43 - "test_sig_table_events.cpp"
Cohesion: 0.07
Nodes (72): 6.1 `core/sig_model/Status.h`, 6.2 Angle, event, normal form (`Angle.h`, `EdgeEvent.h`), 6.3 Event-list functions (`core/sig_compile/Events.h`), 6.5 Level functions — what each mode means, 6.7 VR derivation (`addVrLines`), Signal model contract v1, addVrLines(), checkEvents() (+64 more)

### Community 44 - "ui_init"
Cohesion: 0.36
Nodes (8): init_styles(), pick_display_rotation(), ui_init(), ui_init(), ui_on_invert_cb, ui_on_pattern_cb, ui_on_rpm_cb, ui_on_run_cb

### Community 45 - "Android Home Screen"
Cohesion: 0.31
Nodes (6): main(), test_friendly_name_lookup(), test_legacy_index_out_of_range(), test_legacy_index_sixty_minus_two(), test_legacy_index_zero(), test_with_cam_channel_masks()

### Community 46 - "Connection Screen"
Cohesion: 0.20
Nodes (10): GapPosition, GAP_AT_END, GAP_AT_START, SignalConfig, gapLvl, gapPos, nMiss, nTeeth (+2 more)

### Community 47 - "test_sig_vr.cpp"
Cohesion: 0.09
Nodes (51): CompileOptions, vr_cam, vr_ckp, VrPair, Ckp, Cmp, VrSpec, pair (+43 more)

### Community 48 - "TableCkpGenerator.cpp"
Cohesion: 0.11
Nodes (8): TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::getReverse(), TableCkpGenerator::start(), TableCkpGenerator::stop(), isValidEsp32S3OutputPin()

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

### Community 54 - "Profile"
Cohesion: 0.10
Nodes (45): 6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`), Profile record contract v1, 6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`), crc32(), blockSize(), decodeProfile(), encodedSize(), encodeProfile() (+37 more)

### Community 55 - "test_sig_compile.cpp"
Cohesion: 0.14
Nodes (40): compileWorkBound(), cycleDegrees(), makeRun(), runCount(), runTypeBits(), at(), Bytes, comp() (+32 more)

### Community 56 - "CompressionConfig"
Cohesion: 0.13
Nodes (14): CompressionConfig, custom_curve_256, cyl, dynamic, enabled, offset_deg, peak, rpm_thresh (+6 more)

### Community 57 - "test_sig_model.cpp"
Cohesion: 0.10
Nodes (41): Channel, duty_den, duty_num, enabled, initial_high, invert, mode, phase (+33 more)

### Community 59 - "CustomBuilderScreen.kt"
Cohesion: 0.15
Nodes (17): DslLimits, AddRowButton(), ApplyStep(), buildLanes(), ChannelsStep(), CharCounterRow(), CustomBuilderScreen(), labelFor() (+9 more)

### Community 61 - "sig_golden_profiles.h"
Cohesion: 0.12
Nodes (23): appendUtf8(), base(), buildGolden(), FixtureRecord, bytes, length, name, status (+15 more)

### Community 62 - "Status"
Cohesion: 0.08
Nodes (26): Status, BadArgument, BadDuty, BadEdges, BadEvents, BadKey, BadMode, BadRuns (+18 more)

### Community 67 - "State"
Cohesion: 0.50
Nodes (4): State, CONNECTED, CONNECTING, DISCONNECTED

### Community 74 - "string"
Cohesion: 0.18
Nodes (20): allZero(), checks(), fail(), failures(), finish(), decodeGuarded(), CountField, off (+12 more)

### Community 75 - "compileProfile"
Cohesion: 0.15
Nodes (17): 6.6 Profile compiler (`core/sig_compile/Compile.h`), boundary(), CompileInfo, count, cycle_deg, compileProfile(), genTeeth(), genWindows() (+9 more)

### Community 76 - "randomProfile"
Cohesion: 0.26
Nodes (10): RunType, High, Missing, Teeth, randomProfile(), randomText(), Xorshift32, s (+2 more)

### Community 77 - "cmd_dispatch.cpp"
Cohesion: 0.30
Nodes (10): ack(), cmd_dispatch(), enqName(), enqVal(), findKey(), getId(), getLong(), getStr() (+2 more)

### Community 78 - "Sensor"
Cohesion: 0.15
Nodes (13): Sensor, polarity, ref, type, SensorType, Hall, Optical, Vr (+5 more)

### Community 80 - "CompileRow"
Cohesion: 0.22
Nodes (9): CompileRow, bound, cycle, hallCount, hallCrc, name, vrBound, vrCam (+1 more)

### Community 81 - "VrRow"
Cohesion: 0.25
Nodes (8): VrRow, bound, count, crc, name, status, vrCam, vrCkp

### Community 82 - "4. ESP32 Firmware — Library-by-Library Breakdown"
Cohesion: 0.29
Nodes (7): 4.1 `lib/ckp_gen/` — The Signal Generator Engine, 4.2 `lib/patterns/` — The Pattern Library, 4.3 `lib/dsl/` — The Custom Pattern Language, 4.4 `lib/sweep_compression/` — RPM Sweep & Engine Compression Simulation, 4.5 `lib/ui_lvgl/` — The On-Board Touchscreen UI, 4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection), 4. ESP32 Firmware — Library-by-Library Breakdown

### Community 83 - "ui_get_active_pattern_for_wave"
Cohesion: 0.40
Nodes (6): on_wave_drag(), on_wave_zoom_in(), on_wave_zoom_out(), ui_get_active_pattern_for_wave(), wave_visible_x256(), wave_zoom_by()

## Knowledge Gaps
- **327 isolated node(s):** `out`, `cap`, `n`, `over`, `vr_ckp` (+322 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 644 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **20 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `NdjsonProtocol` connect `.encode` to `AdvancedScreen.kt`, `HomeScreen.kt`, `Protocol Tests`, `TcpClient.kt`, `CustomBuilderScreen.kt`, `DeviceRepository`, `reference_model.py`?**
  _High betweenness centrality (0.108) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Profile` (e.g. with `6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)` and `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)`) actually correct?**
  _`Profile` has 2 INFERRED edges - model-reasoned connections that need verification._
- **What connects `out`, `cap`, `n` to the rest of the system?**
  _327 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `C++ DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.05673076923076923 - nodes in this community are weakly interconnected._
- **Why does `DeviceState` connect `AdvancedScreen.kt` to `AppNav.kt`, `HomeScreen.kt`, `ConnectionViewModel`, `.encode`, `Protocol Tests`, `DeviceRepository`?**
  _High betweenness centrality (0.083) - this node is a cross-community bridge._
- **Should `Android DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.05423728813559322 - nodes in this community are weakly interconnected._
- **Why does `Status` connect `Status` to `string`, `compileProfile`, `test_sig_table_events.cpp`, `test_sig_vr.cpp`, `VrRow`, `stdint`, `Profile`, `test_sig_compile.cpp`, `reference_model.py`?**
  _High betweenness centrality (0.082) - this node is a cross-community bridge._