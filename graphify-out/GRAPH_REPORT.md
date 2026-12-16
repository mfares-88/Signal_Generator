# Graph Report - 00.Signal_Generator  (2026-12-16)

## Corpus Check
- 184 files · ~197,804 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 46 file(s) not represented in the graph (top: .xml 17, .log 9, (none) 8)

## Summary
- 2846 nodes · 6552 edges · 139 communities (117 shown, 22 thin omitted)
- Extraction: 90% EXTRACTED · 10% INFERRED · 0% AMBIGUOUS · INFERRED: 633 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `16590319`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- C++ DSL Compiler
- Android DSL Compiler
- Control Queue Messages
- Pulse Capture
- DiscoveryManager
- main.cpp
- AdvancedScreen.kt
- RPM Keypad UI
- AppState
- .encode
- NDJSON Protocol
- NvsStore.cpp
- Device Repository
- LVGL Home UI
- ConnectionViewModel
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
- app_bus.cpp
- Generator State
- CaptureState
- GenError
- InteractiveWaveform.kt
- Sweep Compression
- AppHost.cpp
- Android Build Outcome
- CaptureRecorder.cpp
- AppNav.kt
- Orchestration Skill
- PatternRef
- HomeScreen.kt
- managerTask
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
- Scenario
- CustomBuilderScreen.kt
- sig_golden_profiles.h
- Status
- requirements
- test_period_handoff.cpp
- .mcp.json
- pio_trust_proxy.sh
- README.md
- Dispatch.cpp
- string
- compileProfile
- NdjsonProtocolTest
- pico_capture.py
- Channel
- Sweep.cpp
- CompileRow
- edge_checks.py
- test_app_dispatch_diff.cpp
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
- ref_world.cpp
- test_builtin_tables_golden.cpp
- tools/capture
- golden_profiles
- Fake
- base_level
- Row
- Digitiser
- my_disp_flush
- check_ports_purity.py
- test_app_dispatch.cpp
- CmdPayload
- SerialSession
- test_app_text.cpp
- CmdType
- frozen/serial_cli.cpp
- board.h
- test_app_json.cpp
- frozen/cmd_dispatch.cpp
- World
- DeviceRepository.kt
- randomProfile
- Writer
- PatternStorage.cpp
- test_gen_log.cpp
- test_board_jc4827w543.cpp
- DslTokenType
- CallResult
- PatternInfo
- FakeLog
- ConnPhase
- ApState
- os
- FakeLog
- .scan
- ValidationResult
- U32Vec
- tools/bench: driving the board and the scope from WSL
- WheelKind
- 5. Android App — Beginner's Guide
- DslRunEntry
- Counter
- pc.sh
- port.sh
- send.sh

## God Nodes (most connected - your core abstractions)
1. `TableCkpGenerator` - 81 edges
2. `Profile` - 58 edges
3. `Status` - 52 edges
4. `Host` - 43 edges
5. `NdjsonProtocol` - 40 edges
6. `Fake` - 39 edges
7. `BuilderState` - 39 edges
8. `ConnectionViewModel` - 36 edges
9. `selfcheck()` - 35 edges
10. `DeviceRepository` - 34 edges

## Surprising Connections (you probably didn't know these)
- `4.1 `lib/ckp_gen/` — The Signal Generator Engine` --references--> `TableCkpGenerator`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/ckp_gen/TableCkpGenerator.h
- `4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15)` --references--> `Settings`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/storage/NvsStore.h
- `🏗️ ESP32-S3 Signal Generator — Architecture Overview` --references--> `AppState`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/AppState.h
- `4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection)` --references--> `Command`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/Command.h
- `4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection)` --references--> `dispatchJson()`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/Dispatch.cpp

## Import Cycles
- None detected.

## Communities (139 total, 22 thin omitted)

### Community 0 - "C++ DSL Compiler"
Cohesion: 0.07
Nodes (42): isAsciiDigit(), isAsciiWhitespace(), isRunSuffix(), isTypeLetter(), Lexer, eof_seen_, err_msg_, error_ (+34 more)

### Community 1 - "Android DSL Compiler"
Cohesion: 0.10
Nodes (31): 4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection), acceptClient(), beginStaJoin(), buildAndSendTelemetry(), deriveApIdentity(), emitLinkFrame(), handleForget(), handleHello() (+23 more)

### Community 2 - "Control Queue Messages"
Cohesion: 0.04
Nodes (31): TableCkpGenerator, _bundle, _bundle_mask, _bundle_width, _cycle_duration_us, _cycle_start_us, _edge_counter, _home_core (+23 more)

### Community 3 - "Pulse Capture"
Cohesion: 0.08
Nodes (28): apply_channel_leds(), apply_pending_updates(), build_advanced_tab(), build_custom_tab(), build_home_tab(), category_for_pattern(), cb_gcd(), cb_lcm() (+20 more)

### Community 4 - "DiscoveryManager"
Cohesion: 0.06
Nodes (5): DiscoveryManager, DiscoveryListener, DiscoveredDevice, SettingsStore, Keys

### Community 5 - "main.cpp"
Cohesion: 0.10
Nodes (18): ui_update_link(), countBusy200ms(), intOrDash(), loop(), printStatLine(), progressToken(), runIsrCost(), ui_task_handler() (+10 more)

### Community 6 - "AdvancedScreen.kt"
Cohesion: 0.09
Nodes (7): ConnectionScreen(), DiscoveryCard(), ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard(), ConnectionUiState

### Community 7 - "RPM Keypad UI"
Cohesion: 0.10
Nodes (15): build.sh script, Build headless / CI, SignalGen Companion — Android App, Install on device, On-device verification deferred — requires physical phone + board, Prerequisites, Run unit tests, SignalGen Companion — Android App (+7 more)

### Community 8 - "AppState"
Cohesion: 0.08
Nodes (44): AppNotes, dsl_error, generation, loopback_error, AppState, base_rpm, channel_mask, drop_count (+36 more)

### Community 9 - ".encode"
Cohesion: 0.20
Nodes (27): NdjsonProtocol, Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame, ForgetWifiFrame (+19 more)

### Community 10 - "NDJSON Protocol"
Cohesion: 0.10
Nodes (32): TableCkpGenerator::TableCkpGenerator(), heap_caps_free(), cb_free_canvas(), cb_go(), close_numeric_keypad(), close_sweep_panel(), close_wave_panel(), kb_hide() (+24 more)

### Community 11 - "NvsStore.cpp"
Cohesion: 0.07
Nodes (37): captureLoopbackTick(), begin(), commitAndClose(), flushPendingRpm(), getInvertMask(), getPatternKey(), getRpm(), getSweep() (+29 more)

### Community 12 - "Device Repository"
Cohesion: 0.16
Nodes (25): dslCompile(), dslFree(), fail(), freeProgramAst(), parse(), parseWheel(), countBitSet(), expectLane() (+17 more)

### Community 13 - "LVGL Home UI"
Cohesion: 0.21
Nodes (21): cb_addrow_btn(), cb_card(), cb_chip(), cb_del_btn(), cb_duty_row(), cb_ledger(), cb_native_slots(), cb_numbox() (+13 more)

### Community 15 - "Connection ViewModel"
Cohesion: 0.25
Nodes (17): failingRule(), main(), run_all(), test_ok_60_2_cam(), test_rule_11_source_too_long(), test_rule_12_duplicate_wheel(), test_rule_1_duplicate_pin(), test_rule_1_pin_out_of_range() (+9 more)

### Community 16 - "Pattern Library"
Cohesion: 0.10
Nodes (20): DslAngularEntry, degrees, ProgramAst, wheels, Rotation, CCW, CW, WheelDef (+12 more)

### Community 17 - "NVS Storage"
Cohesion: 0.11
Nodes (14): ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, _lastLevel (+6 more)

### Community 18 - "TcpClient.kt"
Cohesion: 0.08
Nodes (5): TcpClient, State, CONNECTED, CONNECTING, DISCONNECTED

### Community 19 - "ProvisioningManager"
Cohesion: 0.07
Nodes (4): ProvisioningManager, NetworkCallback, DiscoveredDevice, ServiceLocator

### Community 20 - "CustomBuilderScreen.kt"
Cohesion: 0.08
Nodes (17): DslCompiler, CompiledStats, ValidationError, ValidationResult, BuilderState, ChannelSpec, DslLimits, Rotation (+9 more)

### Community 21 - "test_stall_detect.cpp"
Cohesion: 0.07
Nodes (42): Event, Cleared, None, Persisting, Resumed, Stalled, limitUs(), noteRecovery() (+34 more)

### Community 22 - "Generated Tables"
Cohesion: 0.09
Nodes (22): CbParams, ang, angN, d, n, runN, runs, teeth (+14 more)

### Community 23 - "🏗️ ESP32-S3 Signal Generator — Architecture Overview"
Cohesion: 0.11
Nodes (20): 10. Key Concepts Glossary, 1. The Big Picture — What Does This Project Do?, 2. Top-Level System Diagram, 3. The Command Queue — The Heart of the System, 4.1 `lib/ckp_gen/` — The Signal Generator Engine, 4.2 `lib/patterns/` — The Pattern Library, 4.3 `lib/dsl/` — The Custom Pattern Language, 4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15) (+12 more)

### Community 24 - "test_measure_period.py"
Cohesion: 0.13
Nodes (15): check_includes_resolve(), check_sections(), first_line(), line_of(), main(), p10(), p9_violations(), run_scan() (+7 more)

### Community 25 - "reference_model.py"
Cohesion: 0.14
Nodes (9): add_vr_lines(), check_events(), events_from_levels(), expand(), mask_splits_vr_pair(), shift_levels(), shift_lines(), shift_result() (+1 more)

### Community 26 - "app_bus.cpp"
Cohesion: 0.12
Nodes (11): app_bus::call(), app_bus_owner::complete(), app_bus_owner::receive(), app_bus::readState(), app_bus::submit(), isCallType(), Item, cmd (+3 more)

### Community 27 - "Generator State"
Cohesion: 0.29
Nodes (12): cb_compile_ok(), cb_compiled_stats(), cb_emit_dsl(), cb_emit_wheel(), cb_enabled(), cb_label_of(), cb_pin_of(), cb_render_step5() (+4 more)

### Community 28 - "CaptureState"
Cohesion: 0.25
Nodes (8): CaptureState, armed, done, edges, levels, pin, target_revs, timestamps

### Community 29 - "GenError"
Cohesion: 0.09
Nodes (12): GenError, BAD_RPM, BAD_SLOT_COUNT, BUFFER_OVERFLOW, GPIO_FAIL, NO_TABLE, NOT_INITIALIZED, OK (+4 more)

### Community 30 - "InteractiveWaveform.kt"
Cohesion: 0.12
Nodes (10): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), MeasurementPanel(), MeasureRow(), slotToX() (+2 more)

### Community 31 - "Sweep Compression"
Cohesion: 0.20
Nodes (11): sweepCurrentRpm(), make_status_pill(), on_cb_apply_start(), on_cb_status_tick(), on_sweep_apply(), on_sweep_live_tick(), on_wave_live_tick(), ui_force_output_on() (+3 more)

### Community 32 - "AppHost.cpp"
Cohesion: 0.08
Nodes (13): appHostJson(), appHostSerial(), hostReadState(), hostSubmit(), JsonSink, makeHost(), ioSleepMs(), serialCliBegin() (+5 more)

### Community 33 - "Android Build Outcome"
Cohesion: 0.10
Nodes (3): MainActivity, SignalGenTheme(), WaveformColors

### Community 34 - "CaptureRecorder.cpp"
Cohesion: 0.13
Nodes (7): 4.7 `lib/ckp_capture/` — Signal Capture (Input Recording), captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureStart(), captureStop(), loopbackEnable()

### Community 35 - "AppNav.kt"
Cohesion: 0.06
Nodes (9): AdvancedScreen(), AppNav(), BottomBar(), ConnectionChip(), Dest, Advanced, Connection, Custom (+1 more)

### Community 36 - "Orchestration Skill"
Cohesion: 0.31
Nodes (6): canonicalizeBuffer(), dslCompileAst(), expandWheel(), gcd_u32(), lcm_u32(), makeError()

### Community 37 - "PatternRef"
Cohesion: 0.11
Nodes (20): PatternRef, channel_mask, degrees, name_key, rpm_scaler, slot_count, table, builtinByIndex() (+12 more)

### Community 38 - "HomeScreen.kt"
Cohesion: 0.05
Nodes (5): PatternEntry, ChannelLeds(), HomeScreen(), PatternSelector(), RpmDial()

### Community 39 - "managerTask"
Cohesion: 0.13
Nodes (26): initLittleFS(), littleFsSmokeTest(), applyChecked(), applyFailText(), applyPatternRef(), builtinIndexOf(), cleanupScratchDsl(), clearFaultStop() (+18 more)

### Community 40 - "Device Discovery"
Cohesion: 0.31
Nodes (10): cb_draw_waveform(), cb_expand_wheel(), cb_has_cam(), on_wave_pause(), on_wave_tick(), ui_get_edge_counter(), wave_clear(), wave_hfill() (+2 more)

### Community 41 - "Android App Shell"
Cohesion: 0.33
Nodes (7): make_page_live_arc(), make_page_overlay(), make_value_box(), on_adv_row_sweep(), on_adv_row_wave(), open_sweep_panel(), open_wave_panel()

### Community 42 - "Pattern Storage"
Cohesion: 0.29
Nodes (9): dependencies, opencode-antigravity-auth@^1.3.0, opencode-gemini-auth@^1.3.7, repomix@^1.15.0, sub-agents-mcp@^0.5.1, opencode-antigravity-auth, opencode-gemini-auth, repomix (+1 more)

### Community 43 - "test_sig_table_events.cpp"
Cohesion: 0.06
Nodes (80): 6.1 `core/sig_model/Status.h`, 6.2 Angle, event, normal form (`Angle.h`, `EdgeEvent.h`), 6.3 Event-list functions (`core/sig_compile/Events.h`), 6.5 Level functions — what each mode means, 6.6 Profile compiler (`core/sig_compile/Compile.h`), 6.7 VR derivation (`addVrLines`), Signal model contract v1, addVrLines() (+72 more)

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
Cohesion: 0.07
Nodes (61): builtin_tables fixture, Check and regenerate, Format, Rule, CompileOptions, vr_cam, vr_ckp, VrPair (+53 more)

### Community 48 - "TableCkpGenerator.cpp"
Cohesion: 0.09
Nodes (10): TableCkpGenerator::armTimer(), TableCkpGenerator::failStop(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::getReverse(), TableCkpGenerator::leave() (+2 more)

### Community 49 - "test_slot_period.cpp"
Cohesion: 0.10
Nodes (30): AlarmPlan, alarm_count, reload_count, valid, maxTicks(), minPeriodTicks(), minTicks(), periodAllowed() (+22 more)

### Community 50 - "validate"
Cohesion: 0.25
Nodes (7): expandedSlotCount(), mk(), sameWheel(), validate(), test_rule_10_empty_ast(), test_rule_3_tail_shape_mismatch(), test_rule_5_slot_count_too_small()

### Community 51 - "run_pipeline.sh"
Cohesion: 0.26
Nodes (17): board_build(), c_stop(), emit_line(), first_line_fixed(), first_line_re(), hash_stream(), last_nonempty(), pio_fail_msg() (+9 more)

### Community 52 - "stdint"
Cohesion: 0.12
Nodes (5): ProgramAst, SerialLog, PatternFriendlyName, friendly, key

### Community 53 - "LVGL Initialization"
Cohesion: 0.40
Nodes (5): KpField, max, min, name, out

### Community 54 - "Profile"
Cohesion: 0.14
Nodes (32): 6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`), Profile record contract v1, 6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`), crc32(), blockSize(), decodeProfile(), encodedSize(), encodeProfile() (+24 more)

### Community 55 - "test_sig_compile.cpp"
Cohesion: 0.14
Nodes (39): compileWorkBound(), cycleDegrees(), runCount(), runTypeBits(), at(), Bytes, comp(), eventsCrc() (+31 more)

### Community 56 - "test_nvs_schema.cpp"
Cohesion: 0.08
Nodes (38): Action, Current, Migrate, Newer, Stamp, Untouched, decide(), settle() (+30 more)

### Community 57 - "test_sig_model.cpp"
Cohesion: 0.17
Nodes (28): makeRun(), baseProfile(), eqBoth(), goldenH(), main(), missCh(), setBytes(), symCh() (+20 more)

### Community 58 - "Scenario"
Cohesion: 0.07
Nodes (33): runJson(), runSerial(), refSerialLegacyIdx(), refSerialReset(), begin(), finish(), runJson(), runSerial() (+25 more)

### Community 59 - "CustomBuilderScreen.kt"
Cohesion: 0.14
Nodes (17): AddRowButton(), ApplyStep(), buildLanes(), ChannelsStep(), CharCounterRow(), CustomBuilderScreen(), labelFor(), NavBar() (+9 more)

### Community 61 - "sig_golden_profiles.h"
Cohesion: 0.38
Nodes (8): base(), buildGolden(), miss(), sym(), texts(), used(), win(), testErrors()

### Community 62 - "Status"
Cohesion: 0.06
Nodes (34): Status, BadArgument, BadDuty, BadEdges, BadEvents, BadKey, BadMode, BadRuns (+26 more)

### Community 67 - "test_period_handoff.cpp"
Cohesion: 0.12
Nodes (29): HwTimer, alarm, alarm_en, auto_reload, count, fires_when_past, isr_at, isr_delay (+21 more)

### Community 73 - "Dispatch.cpp"
Cohesion: 0.23
Nodes (34): ack(), callCmd(), dispatchJson(), dispatchText(), dupText(), emitCat(), emitErr(), emitOk() (+26 more)

### Community 74 - "string"
Cohesion: 0.15
Nodes (21): allZero(), FixtureRecord, bytes, length, name, status, RecordFixture, negatives (+13 more)

### Community 75 - "compileProfile"
Cohesion: 0.10
Nodes (28): boundary(), CompileInfo, count, cycle_deg, compileProfile(), genTeeth(), genWindows(), siftDown() (+20 more)

### Community 77 - "pico_capture.py"
Cohesion: 0.17
Nodes (13): build_parser(), chk(), cmd_block(), cmd_stream(), handle_chunk(), on_ready(), Fatal, load_sdk() (+5 more)

### Community 78 - "Channel"
Cohesion: 0.07
Nodes (30): get16(), parseChannels(), Channel, duty_den, duty_num, enabled, initial_high, invert (+22 more)

### Community 79 - "Sweep.cpp"
Cohesion: 0.12
Nodes (26): cfgLock(), cfgUnlock(), IGenerator, nowUs(), SweepConfig, high_rpm, interval_us, low_rpm (+18 more)

### Community 80 - "CompileRow"
Cohesion: 0.22
Nodes (9): CompileRow, bound, cycle, hallCount, hallCrc, name, vrBound, vrCam (+1 more)

### Community 81 - "edge_checks.py"
Cohesion: 0.19
Nodes (10): add_soak_options(), build_parser(), _fmt_t(), InputError, levels_check(), main(), read_edges(), _read_npy() (+2 more)

### Community 82 - "test_app_dispatch_diff.cpp"
Cohesion: 0.19
Nodes (21): main(), addFaults(), compare(), eol(), hexOf(), inputOf(), joinCmds(), jsonString() (+13 more)

### Community 83 - "ui_get_active_pattern_for_wave"
Cohesion: 0.40
Nodes (6): on_wave_drag(), on_wave_zoom_in(), on_wave_zoom_out(), ui_get_active_pattern_for_wave(), wave_visible_x256(), wave_zoom_by()

### Community 84 - "test_edge_checks.py"
Cohesion: 0.22
Nodes (13): check(), crank_60_2(), fixed(), main(), rule_count(), run_cli(), soak(), sweep() (+5 more)

### Community 85 - "selfcheck"
Cohesion: 0.23
Nodes (11): bam(), check_fixtures(), check_tables(), crank_lane_720(), events_to_table(), load_tables(), main(), render_builtin_events() (+3 more)

### Community 86 - "test_measure_period.py"
Cohesion: 0.23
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
Cohesion: 0.29
Nodes (8): build_parser(), find_rising_edges(), g(), InputError, main(), parse_number(), read_capture(), unit_of()

### Community 91 - "compile_expectations"
Cohesion: 0.15
Nodes (9): builtin_events fixture, Emit and check, Format, Rule, compile_expectations(), cycle_deg(), events_bytes(), vr_options() (+1 more)

### Community 92 - ".apply"
Cohesion: 0.28
Nodes (4): TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::start(), TableCkpGenerator::startR(), TableCkpGenerator::stopR()

### Community 93 - "ref_world.cpp"
Cohesion: 0.10
Nodes (15): availableNow(), countedFree(), ref_free(), ref_sscanf(), ref_strtol(), RefSerial::available(), RefSerial::peek(), RefSerial::print() (+7 more)

### Community 95 - "test_builtin_tables_golden.cpp"
Cohesion: 0.38
Nodes (7): fmt(), keyChars(), legacyIndexOf(), main(), readFile(), render(), validate()

### Community 96 - "tools/capture"
Cohesion: 0.22
Nodes (8): block, Calling from WSL, edge_checks.py, Exit codes, Rules, Self-test, stream, tools/capture

### Community 97 - "golden_profiles"
Cohesion: 0.33
Nodes (8): channel(), golden_profiles(), ngc_runs(), profile(), raster_vectors(), selfcheck(), shift_vectors(), small_vectors()

### Community 98 - "Fake"
Cohesion: 0.11
Nodes (13): Fake, alloc_attempts, bad_emit, hi, host, io, next, now (+5 more)

### Community 99 - "base_level"
Cohesion: 0.33
Nodes (3): base_level(), domain_level(), tooth_kinds()

### Community 100 - "Row"
Cohesion: 0.10
Nodes (23): ack(), diff(), keyOf(), label(), Row, calls, check_calls, check_store (+15 more)

### Community 103 - "check_ports_purity.py"
Cohesion: 0.14
Nodes (12): _const_ok(), p9_inline_extern(), compile_header(), data_definitions(), _is_data(), main(), run_scan(), run_selftest() (+4 more)

### Community 104 - "test_app_dispatch.cpp"
Cohesion: 0.17
Nodes (16): faults(), main(), makeSeg(), report(), Rng, s, rpick(), Seg (+8 more)

### Community 105 - "CmdPayload"
Cohesion: 0.10
Nodes (20): CmdPayload, key, name, read, save, sweep, text, val (+12 more)

### Community 106 - "SerialSession"
Cohesion: 0.15
Nodes (18): equalsNoCase(), isKnownTextWord(), legacyOpcode(), legacySelectWheel(), legacySweep(), resetLine(), serialBegin(), SerialIo (+10 more)

### Community 107 - "test_app_text.cpp"
Cohesion: 0.19
Nodes (17): isAlpha(), isDigit(), isSpace(), parseLong32(), scanU32(), scanWord(), toUpper(), L32Vec (+9 more)

### Community 108 - "CmdType"
Cohesion: 0.11
Nodes (18): CmdType, CaptureStart, CaptureStop, DebugIsrCost, DebugStall, DeleteUser, LoadDsl, ReadUserDsl (+10 more)

### Community 109 - "frozen/serial_cli.cpp"
Cohesion: 0.21
Nodes (11): dispatch_text(), emit_pattern_list(), enq(), enqName(), enqSweep(), legacy_opcode(), reset_line(), serialCliBegin() (+3 more)

### Community 110 - "board.h"
Cohesion: 0.13
Nodes (12): caps(), BoardCaps, capture_inputs, display_height, display_width, name, signal_outputs, SignalPins (+4 more)

### Community 111 - "test_app_json.cpp"
Cohesion: 0.25
Nodes (14): decodeStr(), jsonFindKey(), jsonGetId(), jsonGetLong(), jsonGetStr(), jsonStrLen(), jsonTypeIs(), main() (+6 more)

### Community 112 - "frozen/cmd_dispatch.cpp"
Cohesion: 0.27
Nodes (12): ack(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow(), enqName(), enqVal(), findKey(), getId() (+4 more)

### Community 113 - "World"
Cohesion: 0.13
Nodes (14): World, alloc_attempts, enq_attempts, hi, in, json_out, next, now (+6 more)

### Community 115 - "randomProfile"
Cohesion: 0.23
Nodes (10): RunType, High, Missing, Teeth, appendUtf8(), randomProfile(), randomText(), Xorshift32 (+2 more)

### Community 116 - "Writer"
Cohesion: 0.33
Nodes (13): emitI32Line(), emitU32Line(), legacyPrintPattern(), wChar(), wI32(), wInit(), Writer, buf (+5 more)

### Community 117 - "PatternStorage.cpp"
Cohesion: 0.32
Nodes (9): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), loadCompiledCache(), loadDsl(), saveCompiledCache(), saveDsl() (+1 more)

### Community 118 - "test_gen_log.cpp"
Cohesion: 0.33
Nodes (8): genLog(), outputPinUsable(), heap_caps_malloc(), main(), testCutAt127(), testFormatsLikeSnprintf(), testNullSink(), testOneWritePerCall()

### Community 119 - "test_board_jc4827w543.cpp"
Cohesion: 0.25
Nodes (6): ILog, main(), testLogPortCompiles(), testPinRulesAgainstTheOldFunction(), testSignalPinsAndCaps(), testSpotPins()

### Community 120 - "DslTokenType"
Cohesion: 0.20
Nodes (10): DslTokenType, TOK_COLON, TOK_COMMA, TOK_EOF, TOK_ERROR, TOK_FRACTION, TOK_INT, TOK_INT_SUFFIXED (+2 more)

### Community 121 - "CallResult"
Cohesion: 0.22
Nodes (9): CallResult, status, text, CallStatus, NoMemory, NotFound, Ok, Undelivered (+1 more)

### Community 122 - "PatternInfo"
Cohesion: 0.25
Nodes (7): PatternInfo, degrees, key, label, slot_count, table, hostLegacyPattern()

### Community 123 - "FakeLog"
Cohesion: 0.25
Nodes (4): FakeLog, writes, SerialStandIn, captured

### Community 124 - "ConnPhase"
Cohesion: 0.29
Nodes (7): ConnPhase, CONNECTED, CONNECTING, DISCONNECTED, DISCOVERING, ERROR, PROVISIONING

### Community 125 - "ApState"
Cohesion: 0.33
Nodes (6): ApState, BOUND, IDLE, LOST, REQUESTING, UNAVAILABLE

### Community 129 - "ValidationResult"
Cohesion: 0.40
Nodes (5): ValidationResult, message, ok, rule, src_offset

### Community 130 - "U32Vec"
Cohesion: 0.40
Nodes (5): U32Vec, end, in, ok, value

### Community 131 - "tools/bench: driving the board and the scope from WSL"
Cohesion: 0.40
Nodes (4): One-time setup (WSL on Windows), Scope captures, Serial session, tools/bench: driving the board and the scope from WSL

### Community 132 - "WheelKind"
Cohesion: 0.50
Nodes (4): WheelKind, Angular, Missing, Symmetric

### Community 133 - "5. Android App — Beginner's Guide"
Cohesion: 0.67
Nodes (3): 5. Android App — Beginner's Guide, Android File Map, App Architecture

### Community 134 - "DslRunEntry"
Cohesion: 0.67
Nodes (3): DslRunEntry, suffix, value

### Community 135 - "Counter"
Cohesion: 0.67
Nodes (3): Counter, mismatches, run

## Knowledge Gaps
- **587 isolated node(s):** `generation`, `base_rpm`, `sweep_interval_us`, `stall_count`, `drop_count` (+582 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 1014 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **22 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Status` connect `Status` to `string`, `compileProfile`, `test_sig_table_events.cpp`, `Channel`, `test_sig_vr.cpp`, `stdint`, `test_sig_compile.cpp`, `Profile`, `negative_records`?**
  _High betweenness centrality (0.068) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Profile` (e.g. with `6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)` and `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)`) actually correct?**
  _`Profile` has 2 INFERRED edges - model-reasoned connections that need verification._
- **What connects `generation`, `base_rpm`, `sweep_interval_us` to the rest of the system?**
  _587 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `C++ DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.0726764500349406 - nodes in this community are weakly interconnected._
- **Why does `NdjsonProtocol` connect `.encode` to `.scan`, `NdjsonProtocolTest`, `ConnectionViewModel`, `DeviceRepository.kt`, `TcpClient.kt`, `CustomBuilderScreen.kt`?**
  _High betweenness centrality (0.066) - this node is a cross-community bridge._
- **Should `Android DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.10384068278805121 - nodes in this community are weakly interconnected._
- **Why does `TableCkpGenerator` connect `Control Queue Messages` to `.onAlarm`, `PatternRef`, `TableCkpGenerator.cpp`, `test_stall_detect.cpp`, `test_gen_log.cpp`, `🏗️ ESP32-S3 Signal Generator — Architecture Overview`, `.apply`, `GenError`?**
  _High betweenness centrality (0.057) - this node is a cross-community bridge._