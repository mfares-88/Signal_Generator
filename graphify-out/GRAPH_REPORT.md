# Graph Report - 00.Signal_Generator  (2026-12-16)

## Corpus Check
- 131 files · ~169,955 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 82 file(s) not represented in the graph (top: .csv 28, .xml 17, (none) 8)
- WARNING: 82 of 243 files seen (34%) have no supported extractor and are missing from this graph entirely. It may look complete while representing only part of the codebase.

## Summary
- 2251 nodes · 5209 edges · 103 communities (83 shown, 20 thin omitted)
- Extraction: 91% EXTRACTED · 9% INFERRED · 0% AMBIGUOUS · INFERRED: 493 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `6c16d3d7`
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
- test_stall_detect.cpp
- Generated Tables
- 🏗️ ESP32-S3 Signal Generator — Architecture Overview
- test_measure_period.py
- reference_model.py
- SweepCompression.cpp
- Generator State
- CaptureState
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
- test_nvs_schema.cpp
- test_sig_model.cpp
- Gradle Wrapper
- CustomBuilderScreen.kt
- sig_golden_profiles.h
- Status
- requirements
- test_period_handoff.cpp
- .mcp.json
- pio_trust_proxy.sh
- README.md
- string
- compileProfile
- NdjsonProtocolTest
- pico_capture.py
- Profile.h
- SignalGenTheme.kt
- CompileRow
- edge_checks.py
- ChannelSpec
- ui_get_active_pattern_for_wave
- test_edge_checks.py
- selfcheck
- test_measure_period.py
- negative_records
- GenHealth
- SigError
- measure_period.py
- compile_expectations
- .apply
- parse
- string
- test_builtin_tables_golden.cpp
- tools/capture
- golden_profiles
- crc32
- base_level
- arduino
- Digitiser
- my_disp_flush

## God Nodes (most connected - your core abstractions)
1. `TableCkpGenerator` - 75 edges
2. `Profile` - 58 edges
3. `Status` - 52 edges
4. `NdjsonProtocol` - 40 edges
5. `BuilderState` - 39 edges
6. `ConnectionViewModel` - 36 edges
7. `selfcheck()` - 36 edges
8. `DeviceRepository` - 34 edges
9. `managerTask()` - 28 edges
10. `PatternRef` - 26 edges

## Surprising Connections (you probably didn't know these)
- `4.1 `lib/ckp_gen/` — The Signal Generator Engine` --references--> `TableCkpGenerator`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/ckp_gen/TableCkpGenerator.h
- `4.7 `lib/ckp_capture/` — Signal Capture (Input Recording)` --references--> `captureFetchPattern()`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/ckp_capture/CaptureRecorder.cpp
- `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)` --references--> `Channel`  [INFERRED]
  contracts/signal_model/README.md → core/sig_model/Profile.h
- `6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)` --references--> `Profile`  [INFERRED]
  contracts/profile_record/README.md → core/sig_model/Profile.h
- `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)` --references--> `Profile`  [INFERRED]
  contracts/signal_model/README.md → core/sig_model/Profile.h

## Import Cycles
- None detected.

## Communities (103 total, 20 thin omitted)

### Community 0 - "C++ DSL Compiler"
Cohesion: 0.06
Nodes (51): DslTokenType, TOK_COLON, TOK_COMMA, TOK_EOF, TOK_ERROR, TOK_FRACTION, TOK_INT, TOK_INT_SUFFIXED (+43 more)

### Community 1 - "Android DSL Compiler"
Cohesion: 0.08
Nodes (40): ack(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow(), enqName(), enqVal(), findKey(), getId() (+32 more)

### Community 2 - "Control Queue Messages"
Cohesion: 0.04
Nodes (31): TableCkpGenerator, _bundle, _bundle_mask, _bundle_width, _cycle_duration_us, _cycle_start_us, _edge_counter, _home_core (+23 more)

### Community 3 - "Pulse Capture"
Cohesion: 0.08
Nodes (28): apply_channel_leds(), apply_pending_updates(), build_advanced_tab(), build_custom_tab(), build_home_tab(), category_for_pattern(), cb_gcd(), cb_lcm() (+20 more)

### Community 4 - "DiscoveryManager"
Cohesion: 0.08
Nodes (5): DiscoveryManager, DiscoveryListener, DiscoveredDevice, SettingsStore, Keys

### Community 5 - "Signal Configuration"
Cohesion: 0.07
Nodes (38): captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureLoopbackTick(), captureStart(), captureStop(), ui_update_link(), applyChecked() (+30 more)

### Community 6 - "AdvancedScreen.kt"
Cohesion: 0.09
Nodes (9): DeviceState, AdvancedScreen(), ConnectionScreen(), DiscoveryCard(), ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard() (+1 more)

### Community 7 - "RPM Keypad UI"
Cohesion: 0.08
Nodes (22): ConnPhase, CONNECTED, CONNECTING, DISCONNECTED, DISCOVERING, ERROR, PROVISIONING, build.sh script (+14 more)

### Community 8 - "ConnectionViewModel"
Cohesion: 0.08
Nodes (3): ConnectionViewModel, DiscoveredDevice, ServiceLocator

### Community 9 - ".encode"
Cohesion: 0.16
Nodes (28): LinkInfo, NdjsonProtocol, Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame (+20 more)

### Community 10 - "NDJSON Protocol"
Cohesion: 0.10
Nodes (31): heap_caps_free(), cb_free_canvas(), cb_go(), close_numeric_keypad(), close_sweep_panel(), close_wave_panel(), kb_hide(), keypad_update_display() (+23 more)

### Community 11 - "DSL Validator"
Cohesion: 0.11
Nodes (23): begin(), commitAndClose(), flushPendingRpm(), getInvertMask(), getPatternKey(), getRpm(), getSweep(), HandleStore (+15 more)

### Community 12 - "Device Repository"
Cohesion: 0.29
Nodes (14): dslCompile(), dslFree(), countBitSet(), expectLane(), main(), run_all(), test_cam_positions_not_reversed(), test_compile_36_1_with_cam_pulse() (+6 more)

### Community 13 - "LVGL Home UI"
Cohesion: 0.21
Nodes (21): cb_addrow_btn(), cb_card(), cb_chip(), cb_del_btn(), cb_duty_row(), cb_ledger(), cb_native_slots(), cb_numbox() (+13 more)

### Community 15 - "Connection ViewModel"
Cohesion: 0.21
Nodes (20): failingRule(), main(), run_all(), test_ok_60_2_cam(), test_rule_10_empty_ast(), test_rule_11_source_too_long(), test_rule_12_duplicate_wheel(), test_rule_1_duplicate_pin() (+12 more)

### Community 16 - "Pattern Library"
Cohesion: 0.08
Nodes (27): DslAngularEntry, degrees, DslRunEntry, suffix, value, ProgramAst, wheels, Rotation (+19 more)

### Community 17 - "NVS Storage"
Cohesion: 0.11
Nodes (14): ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, _lastLevel (+6 more)

### Community 18 - "TcpClient.kt"
Cohesion: 0.06
Nodes (5): TcpClient, State, CONNECTED, CONNECTING, DISCONNECTED

### Community 19 - "ProvisioningManager"
Cohesion: 0.09
Nodes (8): ProvisioningManager, ApState, BOUND, IDLE, LOST, REQUESTING, UNAVAILABLE, NetworkCallback

### Community 20 - "CustomBuilderScreen.kt"
Cohesion: 0.13
Nodes (7): DslCompiler, CompiledStats, ValidationError, ValidationResult, BuilderState, gapWindows(), DslCompilerTest

### Community 21 - "test_stall_detect.cpp"
Cohesion: 0.07
Nodes (42): Event, Cleared, None, Persisting, Resumed, Stalled, limitUs(), noteRecovery() (+34 more)

### Community 22 - "Generated Tables"
Cohesion: 0.09
Nodes (22): CbParams, ang, angN, d, n, runN, runs, teeth (+14 more)

### Community 23 - "🏗️ ESP32-S3 Signal Generator — Architecture Overview"
Cohesion: 0.10
Nodes (20): 10. Key Concepts Glossary, 1. The Big Picture — What Does This Project Do?, 2. Top-Level System Diagram, 3. The Command Queue — The Heart of the System, 4.1 `lib/ckp_gen/` — The Signal Generator Engine, 4.2 `lib/patterns/` — The Pattern Library, 4.3 `lib/dsl/` — The Custom Pattern Language, 4.4 `lib/sweep_compression/` — RPM Sweep (engine compression simulation removed in cycle 14) (+12 more)

### Community 24 - "test_measure_period.py"
Cohesion: 0.11
Nodes (17): check_includes_resolve(), check_sections(), _const_ok(), first_line(), line_of(), main(), p10(), p9_inline_extern() (+9 more)

### Community 25 - "reference_model.py"
Cohesion: 0.15
Nodes (10): add_vr_lines(), check_events(), events_from_levels(), expand(), mask_splits_vr_pair(), shift_levels(), shift_lines(), shift_result() (+2 more)

### Community 26 - "SweepCompression.cpp"
Cohesion: 0.11
Nodes (26): cfgLock(), cfgUnlock(), IGenerator, nowUs(), SweepConfig, high_rpm, interval_us, low_rpm (+18 more)

### Community 27 - "Generator State"
Cohesion: 0.29
Nodes (12): cb_compile_ok(), cb_compiled_stats(), cb_emit_dsl(), cb_emit_wheel(), cb_enabled(), cb_label_of(), cb_pin_of(), cb_render_step5() (+4 more)

### Community 28 - "CaptureState"
Cohesion: 0.25
Nodes (8): CaptureState, armed, done, edges, levels, pin, target_revs, timestamps

### Community 30 - "InteractiveWaveform.kt"
Cohesion: 0.06
Nodes (11): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), MeasurementPanel(), MeasureRow(), slotToX() (+3 more)

### Community 31 - "Sweep Compression"
Cohesion: 0.20
Nodes (11): sweepCurrentRpm(), make_status_pill(), on_cb_apply_start(), on_cb_status_tick(), on_sweep_apply(), on_sweep_live_tick(), on_wave_live_tick(), ui_force_output_on() (+3 more)

### Community 32 - "Cycle One Review"
Cohesion: 0.33
Nodes (9): dispatch_text(), emit_pattern_list(), enq(), enqName(), enqSweep(), legacy_opcode(), reset_line(), serialCliBegin() (+1 more)

### Community 34 - "Cycle Six Plan"
Cohesion: 0.25
Nodes (9): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), loadCompiledCache(), loadDsl(), saveCompiledCache(), saveDsl() (+1 more)

### Community 35 - "AppNav.kt"
Cohesion: 0.06
Nodes (8): AppNav(), BottomBar(), ConnectionChip(), Dest, Advanced, Connection, Custom, Home

### Community 36 - "Orchestration Skill"
Cohesion: 0.31
Nodes (6): canonicalizeBuffer(), dslCompileAst(), expandWheel(), gcd_u32(), lcm_u32(), makeError()

### Community 37 - "PatternRef"
Cohesion: 0.10
Nodes (23): 4.7 `lib/ckp_capture/` — Signal Capture (Input Recording), loopbackEnable(), PatternRef, channel_mask, degrees, name_key, rpm_scaler, slot_count (+15 more)

### Community 38 - "HomeScreen.kt"
Cohesion: 0.13
Nodes (5): PatternEntry, ChannelLeds(), HomeScreen(), PatternSelector(), RpmDial()

### Community 39 - "GenError"
Cohesion: 0.15
Nodes (12): GenError, BAD_RPM, BAD_SLOT_COUNT, BUFFER_OVERFLOW, GPIO_FAIL, NO_TABLE, NOT_INITIALIZED, OK (+4 more)

### Community 40 - "Device Discovery"
Cohesion: 0.31
Nodes (10): cb_draw_waveform(), cb_expand_wheel(), cb_has_cam(), on_wave_pause(), on_wave_tick(), ui_get_edge_counter(), wave_clear(), wave_hfill() (+2 more)

### Community 41 - "Android App Shell"
Cohesion: 0.29
Nodes (8): heap_caps_malloc(), make_page_live_arc(), make_page_overlay(), make_value_box(), on_adv_row_sweep(), on_adv_row_wave(), open_sweep_panel(), open_wave_panel()

### Community 42 - "Pattern Storage"
Cohesion: 0.29
Nodes (9): dependencies, opencode-antigravity-auth@^1.3.0, opencode-gemini-auth@^1.3.7, repomix@^1.15.0, sub-agents-mcp@^0.5.1, opencode-antigravity-auth, opencode-gemini-auth, repomix (+1 more)

### Community 43 - "test_sig_table_events.cpp"
Cohesion: 0.07
Nodes (74): 6.1 `core/sig_model/Status.h`, 6.2 Angle, event, normal form (`Angle.h`, `EdgeEvent.h`), 6.3 Event-list functions (`core/sig_compile/Events.h`), 6.5 Level functions — what each mode means, 6.7 VR derivation (`addVrLines`), Signal model contract v1, addVrLines(), checkEvents() (+66 more)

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
Cohesion: 0.08
Nodes (50): CompileOptions, vr_cam, vr_ckp, VrPair, Ckp, Cmp, VrSpec, pair (+42 more)

### Community 48 - "TableCkpGenerator.cpp"
Cohesion: 0.11
Nodes (11): TableCkpGenerator::armTimer(), TableCkpGenerator::enter(), TableCkpGenerator::failStop(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::getReverse() (+3 more)

### Community 49 - "test_slot_period.cpp"
Cohesion: 0.10
Nodes (30): AlarmPlan, alarm_count, reload_count, valid, maxTicks(), minPeriodTicks(), minTicks(), periodAllowed() (+22 more)

### Community 50 - "validate"
Cohesion: 0.19
Nodes (10): expandedSlotCount(), mk(), ProgramAst, sameWheel(), validate(), ValidationResult, message, ok (+2 more)

### Community 51 - "run_pipeline.sh"
Cohesion: 0.26
Nodes (17): board_build(), c_stop(), emit_line(), first_line_fixed(), first_line_re(), hash_stream(), last_nonempty(), pio_fail_msg() (+9 more)

### Community 52 - "stdint"
Cohesion: 0.13
Nodes (3): PatternFriendlyName, friendly, key

### Community 53 - "LVGL Initialization"
Cohesion: 0.40
Nodes (5): KpField, max, min, name, out

### Community 54 - "Profile"
Cohesion: 0.14
Nodes (27): 6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`), Profile record contract v1, 6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`), crc32(), blockSize(), decodeProfile(), encodedSize(), encodeProfile() (+19 more)

### Community 55 - "test_sig_compile.cpp"
Cohesion: 0.14
Nodes (40): makeRun(), base(), buildGolden(), miss(), sym(), used(), win(), at() (+32 more)

### Community 56 - "test_nvs_schema.cpp"
Cohesion: 0.08
Nodes (38): Action, Current, Migrate, Newer, Stamp, Untouched, decide(), settle() (+30 more)

### Community 57 - "test_sig_model.cpp"
Cohesion: 0.09
Nodes (43): Channel, duty_den, duty_num, enabled, initial_high, invert, mode, phase (+35 more)

### Community 59 - "CustomBuilderScreen.kt"
Cohesion: 0.12
Nodes (16): AddRowButton(), ApplyStep(), buildLanes(), ChannelsStep(), CharCounterRow(), CustomBuilderScreen(), labelFor(), NavBar() (+8 more)

### Community 61 - "sig_golden_profiles.h"
Cohesion: 0.12
Nodes (28): appendUtf8(), FixtureRecord, bytes, length, name, status, goldenName(), hexToBytes() (+20 more)

### Community 62 - "Status"
Cohesion: 0.06
Nodes (35): Status, BadArgument, BadDuty, BadEdges, BadEvents, BadKey, BadMode, BadRuns (+27 more)

### Community 67 - "test_period_handoff.cpp"
Cohesion: 0.12
Nodes (29): HwTimer, alarm, alarm_en, auto_reload, count, fires_when_past, isr_at, isr_delay (+21 more)

### Community 74 - "string"
Cohesion: 0.18
Nodes (19): allZero(), randomProfile(), randomText(), Xorshift32, s, CountField, off, width (+11 more)

### Community 75 - "compileProfile"
Cohesion: 0.10
Nodes (34): 6.6 Profile compiler (`core/sig_compile/Compile.h`), boundary(), CompileInfo, count, cycle_deg, compileProfile(), compileWorkBound(), genTeeth() (+26 more)

### Community 77 - "pico_capture.py"
Cohesion: 0.17
Nodes (13): build_parser(), chk(), cmd_block(), cmd_stream(), handle_chunk(), on_ready(), Fatal, load_sdk() (+5 more)

### Community 78 - "Profile.h"
Cohesion: 0.13
Nodes (15): RunType, High, Missing, Teeth, Sensor, polarity, ref, type (+7 more)

### Community 80 - "CompileRow"
Cohesion: 0.22
Nodes (9): CompileRow, bound, cycle, hallCount, hallCrc, name, vrBound, vrCam (+1 more)

### Community 81 - "edge_checks.py"
Cohesion: 0.19
Nodes (10): add_soak_options(), build_parser(), _fmt_t(), InputError, levels_check(), main(), read_edges(), _read_npy() (+2 more)

### Community 82 - "ChannelSpec"
Cohesion: 0.16
Nodes (10): ChannelSpec, DslLimits, Rotation, CCW, CW, RunRow, WheelKind, ANG (+2 more)

### Community 83 - "ui_get_active_pattern_for_wave"
Cohesion: 0.40
Nodes (6): on_wave_drag(), on_wave_zoom_in(), on_wave_zoom_out(), ui_get_active_pattern_for_wave(), wave_visible_x256(), wave_zoom_by()

### Community 84 - "test_edge_checks.py"
Cohesion: 0.22
Nodes (13): check(), crank_60_2(), fixed(), main(), rule_count(), run_cli(), soak(), sweep() (+5 more)

### Community 85 - "selfcheck"
Cohesion: 0.24
Nodes (12): bam(), check_fixtures(), check_tables(), crank_lane_720(), events_to_table(), load_tables(), main(), render_builtin_events() (+4 more)

### Community 86 - "test_measure_period.py"
Cohesion: 0.21
Nodes (10): check(), check_stdlib_only(), expect(), fmt(), main(), make_wave(), run(), tool_imports() (+2 more)

### Community 87 - "negative_records"
Cohesion: 0.16
Nodes (9): Emit and check, Format, profile_records fixture, Rule, encode(), negative_records(), mut(), raw() (+1 more)

### Community 88 - "GenHealth"
Cohesion: 0.12
Nodes (16): GenHealth, age_ms, bound_ticks, count0, count1, edge, event, limit_ms (+8 more)

### Community 89 - "SigError"
Cohesion: 0.23
Nodes (8): check_key_bytes(), check_text_bytes(), compile_profile(), decode(), take(), SigError, _utf8(), validate()

### Community 90 - "measure_period.py"
Cohesion: 0.32
Nodes (8): build_parser(), find_rising_edges(), g(), InputError, main(), parse_number(), read_capture(), unit_of()

### Community 91 - "compile_expectations"
Cohesion: 0.15
Nodes (9): builtin_events fixture, Emit and check, Format, Rule, compile_expectations(), cycle_deg(), events_bytes(), vr_options() (+1 more)

### Community 92 - ".apply"
Cohesion: 0.36
Nodes (3): TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::start(), TableCkpGenerator::stop()

### Community 93 - "parse"
Cohesion: 0.42
Nodes (9): expectedMsg(), fail(), freeProgramAst(), parse(), parseWheel(), test_parse_36_1_with_cam(), test_parse_4cyl_distributor(), test_parse_60_2_with_halfmoon() (+1 more)

### Community 94 - "string"
Cohesion: 0.22
Nodes (3): checkSource(), main(), toProfile()

### Community 95 - "test_builtin_tables_golden.cpp"
Cohesion: 0.38
Nodes (7): fmt(), keyChars(), legacyIndexOf(), main(), readFile(), render(), validate()

### Community 96 - "tools/capture"
Cohesion: 0.22
Nodes (8): block, Calling from WSL, edge_checks.py, Exit codes, Rules, Self-test, stream, tools/capture

### Community 97 - "golden_profiles"
Cohesion: 0.36
Nodes (6): channel(), golden_profiles(), ngc_runs(), profile(), raster_vectors(), small_vectors()

### Community 98 - "crc32"
Cohesion: 0.29
Nodes (6): builtin_tables fixture, Check and regenerate, Format, Rule, crc32(), eventsCrc()

### Community 99 - "base_level"
Cohesion: 0.33
Nodes (3): base_level(), domain_level(), tooth_kinds()

## Knowledge Gaps
- **411 isolated node(s):** `OK`, `NOT_INITIALIZED`, `NO_TABLE`, `BAD_SLOT_COUNT`, `BAD_RPM` (+406 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 775 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **20 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `NdjsonProtocol` connect `.encode` to `AdvancedScreen.kt`, `NdjsonProtocolTest`, `Protocol Tests`, `TcpClient.kt`, `ChannelSpec`, `selfcheck`?**
  _High betweenness centrality (0.106) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Profile` (e.g. with `6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)` and `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)`) actually correct?**
  _`Profile` has 2 INFERRED edges - model-reasoned connections that need verification._
- **What connects `OK`, `NOT_INITIALIZED`, `NO_TABLE` to the rest of the system?**
  _411 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `C++ DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.05673076923076923 - nodes in this community are weakly interconnected._
- **Why does `DeviceState` connect `AdvancedScreen.kt` to `AppNav.kt`, `HomeScreen.kt`, `ConnectionViewModel`, `.encode`, `Protocol Tests`, `TcpClient.kt`?**
  _High betweenness centrality (0.075) - this node is a cross-community bridge._
- **Should `Android DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.08 - nodes in this community are weakly interconnected._
- **Why does `CustomBuilderScreen()` connect `CustomBuilderScreen.kt` to `AppNav.kt`, `CustomBuilderScreen.kt`?**
  _High betweenness centrality (0.070) - this node is a cross-community bridge._