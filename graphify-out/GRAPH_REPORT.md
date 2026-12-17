# Graph Report - 00.Signal_Generator  (2026-12-17)

## Corpus Check
- 1025 files · ~424,385 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 627 file(s) not represented in the graph (top: .log 362, (none) 143, .err 40)
- WARNING: 627 of 2526 files seen (25%) have no supported extractor and are missing from this graph entirely. It may look complete while representing only part of the codebase.

## Summary
- 5235 nodes · 11982 edges · 245 communities (212 shown, 33 thin omitted)
- Extraction: 87% EXTRACTED · 13% INFERRED · 0% AMBIGUOUS · INFERRED: 1502 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `4356167e`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- test_dsl_lexer.cpp
- Android DSL Compiler
- Control Queue Messages
- display_jc4827w543.cpp
- DiscoveryManager
- exec_ports_esp.cpp
- RPM Keypad UI
- AppState
- .encode
- test_ui_registry.cpp
- NvsStore.cpp
- Device Repository
- Scenario
- ConnectionViewModel
- world16.cpp
- WheelDef
- NVS Storage
- TcpClient.kt
- ProvisioningManager
- CustomBuilderScreen.kt
- test_stall_detect.cpp
- Fake
- 🏗️ ESP32-S3 Signal Generator — Architecture Overview
- test_measure_period.py
- reference_model.py
- app_bus.cpp
- exec16_ports.h
- ref16_shims.cpp
- GenError
- InteractiveWaveform.kt
- Exec
- AppHost.cpp
- Android Build Outcome
- ProfileJson.cpp
- AppNav.kt
- dslCompileAst
- PatternRef
- ExecPorts
- main.cpp
- screen_wave.cpp
- Run
- Pattern Storage
- test_sig_table_events.cpp
- SavedList
- Android Home Screen
- Connection Screen
- test_sig_vr.cpp
- TableCkpGenerator.cpp
- StoredList
- ui_widgets.cpp
- run_pipeline.sh
- stdint
- TableCkpGenerator
- validateProfile
- test_sig_compile.cpp
- test_nvs_schema.cpp
- test_sig_model.cpp
- Scenario
- CustomBuilderScreen.kt
- screen_home.cpp
- Status
- requirements
- test_period_handoff.cpp
- test_ui_picker.cpp
- .mcp.json
- pio_trust_proxy.sh
- README.md
- Dispatch.cpp
- lineInt
- Profile
- NdjsonProtocolTest
- pico_capture.py
- Channel
- Sweep.cpp
- CompileRow
- edge_checks.py
- test_app_dispatch_diff.cpp
- AppState
- test_edge_checks.py
- selfcheck
- test_measure_period.py
- negative_records
- GenHealth
- SigError
- measure_period.py
- compile_expectations
- siggen_core.cpp
- string
- NumEntry
- test_builtin_tables_golden.cpp
- tools/capture
- golden_profiles
- Fake
- base_level
- Row
- Digitiser
- main
- testSessionRows
- test_app_dispatch.cpp
- CmdPayload
- SerialSession
- test_app_text.cpp
- CmdType
- ref_world.cpp
- BoardCaps
- test_app_json.cpp
- frozen/cmd_dispatch.cpp
- World
- test_ui_wave_raster.cpp
- test_sig_codec_fuzz.cpp
- test_ui_wave_measure.cpp
- PatternStorage.cpp
- test_board_jc4827w543.cpp
- FakeLog
- tapText
- CallResult
- PatternInfo
- EngErr
- scenarios.cpp
- LogId
- os
- idf_p4_waveshare10/main/main.c
- ExecBind.cpp
- ValidationResult
- test_app_executor.cpp
- tools/bench: driving the board and the scope from WSL
- HealthRaw
- Health
- IPulseEngine
- fake_bus.cpp
- pc.sh
- port.sh
- send.sh
- PulseEngineAdapter
- TelHooks.cpp
- ui_internal.h
- board_host_sim.cpp
- LogArgs
- PatternDir
- PatternEntry
- Core
- test_exec_log.cpp
- test_app_executor_diff.cpp
- Eng
- Updates
- World
- run_fixtures.mjs
- test_wasm_surface.cpp
- audit.cpp
- RefSerial
- makeScenario
- testViewsRows
- fixtures.mjs
- ui_keypad.cpp
- ui_picker.cpp
- FakeClock
- _candidate
- builtin_tables fixture
- Clock
- test_dsl_validator.cpp
- main.js
- selfcheck
- IClock
- _fail
- test_ui_stepper.cpp
- Metrics
- test_sig_json.cpp
- check_ports_purity.py
- record
- Session
- OpCode
- lvgl/main.cpp
- compileProfile
- spike_screen.c
- @playwright/test
- json_rows
- view
- helpers.mjs
- default_profile
- screen_sweep.cpp
- Session
- .printf
- buildPanels
- input_refusal.spec.mjs
- wasm/build.sh
- serve.mjs
- Guarded
- main
- FakeEngine
- view.js
- refresh
- ConnectionViewModel.kt
- json_rows
- Load
- core.js
- .applyR
- dependencies
- run_sim.sh
- loop_b.sh
- scenarios
- dependencies
- Tk
- SensorType
- W
- fault
- Field
- TableInfo
- DslTokenType
- Row
- Sink
- NumField
- Cycle 19 ESP-IDF spikes (Phase 2, Track P)
- U32Vec
- CaptureState
- VrRow
- test_ui_metrics.cpp
- Area
- SavedEntry
- Lx
- lcd_start
- flash_spike.sh
- verify_s3_regions.sh
- runForked
- OpText
- PixelMem
- ui_keypad.cpp
- SignalPins
- Cursor
- build_spikes.sh
- engApply
- Built
- utf8_sequence_length
- SerialLog
- PatternFriendlyName
- touch_read_cb
- shim/EdgePulseCapture.h
- ownSaved

## God Nodes (most connected - your core abstractions)
1. `Profile` - 96 edges
2. `TableCkpGenerator` - 88 edges
3. `Fake` - 56 edges
4. `Fake` - 48 edges
5. `Host` - 44 edges
6. `4. WASM surface — `wasm_abi.json`, `adapters/wasm/siggen_core.cpp`` - 43 edges
7. `tr()` - 41 edges
8. `NdjsonProtocol` - 40 edges
9. `PatternRef` - 39 edges
10. `Run` - 39 edges

## Surprising Connections (you probably didn't know these)
- `4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15)` --references--> `Settings`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/Executor.h
- `🏗️ ESP32-S3 Signal Generator — Architecture Overview` --references--> `AppState`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/AppState.h
- `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)` --references--> `Channel`  [INFERRED]
  contracts/signal_model/README.md → core/sig_model/Profile.h
- `10. Key Concepts Glossary` --references--> `Command`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/Command.h
- `4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection)` --references--> `Command`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/Command.h

## Import Cycles
- None detected.

## Communities (245 total, 33 thin omitted)

### Community 0 - "test_dsl_lexer.cpp"
Cohesion: 0.07
Nodes (45): isAsciiDigit(), isAsciiWhitespace(), isRunSuffix(), isTypeLetter(), Lexer, eof_seen_, err_msg_, error_ (+37 more)

### Community 1 - "Android DSL Compiler"
Cohesion: 0.08
Nodes (32): appHostJson(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow(), acceptClient(), beginStaJoin(), buildAndSendTelemetry(), deriveApIdentity() (+24 more)

### Community 2 - "Control Queue Messages"
Cohesion: 0.04
Nodes (31): TableCkpGenerator, _bundle, _bundle_mask, _bundle_width, _cycle_duration_us, _cycle_start_us, _edge_counter, _home_core (+23 more)

### Community 3 - "display_jc4827w543.cpp"
Cohesion: 0.08
Nodes (13): my_disp_flush(), my_print(), my_touchpad_read(), pick_display_rotation(), pixelAlloc(), pixelFree(), uiRuntimeStart(), TableCkpGenerator::TableCkpGenerator() (+5 more)

### Community 4 - "DiscoveryManager"
Cohesion: 0.08
Nodes (5): DiscoveryManager, DiscoveryListener, DiscoveredDevice, SettingsStore, Keys

### Community 5 - "exec_ports_esp.cpp"
Cohesion: 0.04
Nodes (14): captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureLoopbackTick(), captureStop(), onEdge(), ArduinoClock, capLoopbackPoll() (+6 more)

### Community 7 - "RPM Keypad UI"
Cohesion: 0.13
Nodes (11): build.sh script, Build headless / CI, SignalGen Companion — Android App, Install on device, On-device verification deferred — requires physical phone + board, Prerequisites, Run unit tests, SignalGen Companion — Android App (+3 more)

### Community 8 - "AppState"
Cohesion: 0.14
Nodes (29): AppNotes, dsl_error, generation, loopback_error, copyCut(), notesInit(), notesSetDslError(), notesSetLoopbackError() (+21 more)

### Community 9 - ".encode"
Cohesion: 0.18
Nodes (28): LinkInfo, NdjsonProtocol, Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame (+20 more)

### Community 10 - "test_ui_registry.cpp"
Cohesion: 0.08
Nodes (42): UiClass, Compact, Expanded, Headless, uiClassFor(), offered(), offeredAt(), offeredCount() (+34 more)

### Community 11 - "NvsStore.cpp"
Cohesion: 0.11
Nodes (28): begin(), commitAndClose(), flushPendingRpm(), getInvertMask(), getPatternKey(), getRpm(), getSweep(), HandleStore (+20 more)

### Community 12 - "Device Repository"
Cohesion: 0.18
Nodes (22): dslCompile(), dslFree(), freeProgramAst(), countBitSet(), expectLane(), main(), run_all(), test_cam_positions_not_reversed() (+14 more)

### Community 13 - "Scenario"
Cohesion: 0.05
Nodes (41): Scenario, boot_high, boot_interval, boot_invert, boot_key_idx, boot_key_kind, boot_low, boot_mode (+33 more)

### Community 14 - "ConnectionViewModel"
Cohesion: 0.10
Nodes (3): ScanResultEntry, DeviceRepository, ConnectionViewModel

### Community 15 - "world16.cpp"
Cohesion: 0.09
Nodes (25): engFreeze(), engSetInvert(), loopHasError(), loopMsg(), loopTick(), nextStep(), nvsSaveAll(), nvsSetRpmDebounced() (+17 more)

### Community 16 - "WheelDef"
Cohesion: 0.07
Nodes (31): DslAngularEntry, degrees, DslRunEntry, suffix, value, ProgramAst, wheels, Rotation (+23 more)

### Community 17 - "NVS Storage"
Cohesion: 0.11
Nodes (14): ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, _lastLevel (+6 more)

### Community 18 - "TcpClient.kt"
Cohesion: 0.07
Nodes (5): TcpClient, State, CONNECTED, CONNECTING, DISCONNECTED

### Community 19 - "ProvisioningManager"
Cohesion: 0.08
Nodes (8): ProvisioningManager, ApState, BOUND, IDLE, LOST, REQUESTING, UNAVAILABLE, NetworkCallback

### Community 20 - "CustomBuilderScreen.kt"
Cohesion: 0.08
Nodes (17): DslCompiler, CompiledStats, ValidationError, ValidationResult, BuilderState, ChannelSpec, DslLimits, Rotation (+9 more)

### Community 21 - "test_stall_detect.cpp"
Cohesion: 0.07
Nodes (42): Event, Cleared, None, Persisting, Resumed, Stalled, limitUs(), noteRecovery() (+34 more)

### Community 22 - "Fake"
Cohesion: 0.05
Nodes (44): Fake, abuf, adopt_null, alloc_fail, apply_err, apply_fail_count, builtin, busy (+36 more)

### Community 23 - "🏗️ ESP32-S3 Signal Generator — Architecture Overview"
Cohesion: 0.09
Nodes (25): 10. Key Concepts Glossary, 1. The Big Picture — What Does This Project Do?, 2. Top-Level System Diagram, 3. The Command Queue — The Heart of the System, 4.1 `lib/ckp_gen/` — The Signal Generator Engine, 4.2 `lib/patterns/` — The Pattern Library, 4.3 `lib/dsl/` — The Custom Pattern Language, 4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15) (+17 more)

### Community 24 - "test_measure_period.py"
Cohesion: 0.12
Nodes (16): check_includes_resolve(), check_sections(), first_line(), line_of(), main(), p10(), p11(), p9_violations() (+8 more)

### Community 25 - "reference_model.py"
Cohesion: 0.14
Nodes (9): add_vr_lines(), check_events(), events_from_levels(), expand(), mask_splits_vr_pair(), shift_levels(), shift_lines(), shift_result() (+1 more)

### Community 26 - "app_bus.cpp"
Cohesion: 0.09
Nodes (16): app_bus::call(), app_bus_owner::complete(), app_bus_owner::receive(), app_bus_owner::setActiveTable(), app_bus::readState(), app_bus::submit(), copyStateFn(), isCallType() (+8 more)

### Community 27 - "exec16_ports.h"
Cohesion: 0.06
Nodes (11): capStart(), clock(), engine(), hCompile(), hLastError(), lastCompileError(), makePorts(), runExecStream() (+3 more)

### Community 28 - "ref16_shims.cpp"
Cohesion: 0.05
Nodes (6): diagStackFree(), ref16_dslCompile(), sweepInit(), textFree(), ui_show_error(), uxTaskGetStackHighWaterMark()

### Community 29 - "GenError"
Cohesion: 0.07
Nodes (16): GenError, BAD_RPM, BAD_SLOT_COUNT, BUFFER_OVERFLOW, GPIO_FAIL, NO_TABLE, NOT_INITIALIZED, OK (+8 more)

### Community 30 - "InteractiveWaveform.kt"
Cohesion: 0.12
Nodes (10): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), MeasurementPanel(), MeasureRow(), slotToX() (+2 more)

### Community 31 - "Exec"
Cohesion: 0.07
Nodes (32): appendBounded(), Exec, active, cfg_rpm, fault_stop, has_active, health, inverted (+24 more)

### Community 32 - "AppHost.cpp"
Cohesion: 0.09
Nodes (8): appHostSerial(), hostReadState(), JsonSink, makeHost(), serialCliBegin(), serialCliPoll(), ui_task_handler(), loop()

### Community 33 - "Android Build Outcome"
Cohesion: 0.10
Nodes (3): MainActivity, SignalGenTheme(), WaveformColors

### Community 34 - "ProfileJson.cpp"
Cohesion: 0.27
Nodes (17): checkNumber(), checkString(), copyText(), decodeStr(), hex4(), hexVal(), isDigit(), isWs() (+9 more)

### Community 35 - "AppNav.kt"
Cohesion: 0.05
Nodes (24): DeviceState, AdvancedScreen(), ConnectionScreen(), DiscoveryCard(), ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard() (+16 more)

### Community 36 - "dslCompileAst"
Cohesion: 0.38
Nodes (4): canonicalizeBuffer(), dslCompileAst(), expandWheel(), makeError()

### Community 37 - "PatternRef"
Cohesion: 0.08
Nodes (28): PatternRef, channel_mask, degrees, name_key, rpm_scaler, slot_count, table, builtinByIndex() (+20 more)

### Community 38 - "ExecPorts"
Cohesion: 0.08
Nodes (27): CaptureOps, ctx, DiagOps, ctx, DslOps, ctx, execCommand(), ExecPorts (+19 more)

### Community 39 - "main.cpp"
Cohesion: 0.07
Nodes (38): 4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection), telHooks(), ILog, initLittleFS(), littleFsSetLog(), littleFsSmokeTest(), logf(), logText() (+30 more)

### Community 40 - "screen_wave.cpp"
Cohesion: 0.09
Nodes (47): close_wave_panel(), compute_cols(), dash_len(), draw_lines(), fmt_deg(), fmt_freq(), fmt_time(), Frame (+39 more)

### Community 41 - "Run"
Cohesion: 0.19
Nodes (3): engErrText(), applyFailText(), Run

### Community 42 - "Pattern Storage"
Cohesion: 0.29
Nodes (9): dependencies, opencode-antigravity-auth@^1.3.0, opencode-gemini-auth@^1.3.7, repomix@^1.15.0, sub-agents-mcp@^0.5.1, opencode-antigravity-auth, opencode-gemini-auth, repomix (+1 more)

### Community 43 - "test_sig_table_events.cpp"
Cohesion: 0.07
Nodes (74): 6.1 `core/sig_model/Status.h`, 6.2 Angle, event, normal form (`Angle.h`, `EdgeEvent.h`), 6.3 Event-list functions (`core/sig_compile/Events.h`), 6.5 Level functions — what each mode means, 6.6 Profile compiler (`core/sig_compile/Compile.h`), 6.7 VR derivation (`addVrLines`), Signal model contract v1, addVrLines() (+66 more)

### Community 44 - "SavedList"
Cohesion: 0.25
Nodes (21): savedAdd(), savedBegin(), savedFind(), savedInit(), SavedList, active, count, entry (+13 more)

### Community 45 - "Android Home Screen"
Cohesion: 0.31
Nodes (6): main(), test_friendly_name_lookup(), test_legacy_index_out_of_range(), test_legacy_index_sixty_minus_two(), test_legacy_index_zero(), test_with_cam_channel_masks()

### Community 46 - "Connection Screen"
Cohesion: 0.20
Nodes (10): GapPosition, GAP_AT_END, GAP_AT_START, SignalConfig, gapLvl, gapPos, nMiss, nTeeth (+2 more)

### Community 47 - "test_sig_vr.cpp"
Cohesion: 0.07
Nodes (69): CompileInfo, count, cycle_deg, CompileOptions, vr_cam, vr_ckp, VrPair, Ckp (+61 more)

### Community 48 - "TableCkpGenerator.cpp"
Cohesion: 0.07
Nodes (13): TableCkpGenerator::armTimer(), TableCkpGenerator::failStop(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::getReverse(), TableCkpGenerator::leave() (+5 more)

### Community 49 - "StoredList"
Cohesion: 0.06
Nodes (60): storedAdopt(), storedBegin(), storedFind(), storedInit(), StoredList, active, count, full (+52 more)

### Community 50 - "ui_widgets.cpp"
Cohesion: 0.11
Nodes (35): on_sweep_apply(), on_sweep_live_tick(), open_sweep_panel(), refresh_bar(), cell(), make_handle(), make_readout(), make_tool() (+27 more)

### Community 51 - "run_pipeline.sh"
Cohesion: 0.22
Nodes (18): board_build(), c_stop(), emit_line(), first_line_fixed(), first_line_re(), hash_stream(), last_nonempty(), pio_fail_msg() (+10 more)

### Community 52 - "stdint"
Cohesion: 0.08
Nodes (5): ProgramAst, IClock, ILog, IGenerator, lv_obj_t

### Community 53 - "TableCkpGenerator"
Cohesion: 0.09
Nodes (8): TableCkpGenerator, TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::isRunning(), TableCkpGenerator::setInverted()

### Community 54 - "validateProfile"
Cohesion: 0.12
Nodes (37): Rules for every operation, Order inside the walk (G1a), `profileFromJson`, 6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`), Profile record contract v1, 6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`), crc32(), blockSize() (+29 more)

### Community 55 - "test_sig_compile.cpp"
Cohesion: 0.12
Nodes (41): cycleDegrees(), base(), buildGolden(), miss(), sym(), texts(), used(), win() (+33 more)

### Community 56 - "test_nvs_schema.cpp"
Cohesion: 0.08
Nodes (38): Action, Current, Migrate, Newer, Stamp, Untouched, decide(), settle() (+30 more)

### Community 57 - "test_sig_model.cpp"
Cohesion: 0.16
Nodes (27): baseProfile(), eqBoth(), expectStatus(), goldenH(), main(), missCh(), neBoth(), setBytes() (+19 more)

### Community 58 - "Scenario"
Cohesion: 0.06
Nodes (36): runJson(), runSerial(), runSerialPos(), refSerialLegacyIdx(), refSerialReset(), begin(), finish(), runJson() (+28 more)

### Community 59 - "CustomBuilderScreen.kt"
Cohesion: 0.15
Nodes (17): AddRowButton(), ApplyStep(), buildLanes(), ChannelsStep(), CharCounterRow(), CustomBuilderScreen(), labelFor(), NavBar() (+9 more)

### Community 61 - "screen_home.cpp"
Cohesion: 0.16
Nodes (27): apply_channel_leds(), build_home_tab(), builtin_label(), home_apply(), make_led(), note_rpm_action(), on_arc_changed(), on_invert_clicked() (+19 more)

### Community 62 - "Status"
Cohesion: 0.07
Nodes (30): Status, BadArgument, BadDuty, BadEdges, BadEvents, BadKey, BadMode, BadRuns (+22 more)

### Community 67 - "test_period_handoff.cpp"
Cohesion: 0.12
Nodes (28): HwTimer, alarm_en, auto_reload, count, fires_when_past, isr_at, isr_delay, load (+20 more)

### Community 68 - "test_ui_picker.cpp"
Cohesion: 0.08
Nodes (28): ciLower(), ciSubstr(), isWordBoundary(), pickBuild(), pickFind(), PickItem, alt, index (+20 more)

### Community 73 - "Dispatch.cpp"
Cohesion: 0.24
Nodes (31): callCmd(), dispatchText(), dupText(), emitCat(), emitErr(), emitOk(), emitPatternList(), emitStr() (+23 more)

### Community 74 - "lineInt"
Cohesion: 0.16
Nodes (14): profileFromHex(), appendUtf8(), FixtureRecord, bytes, length, name, status, hexToBytes() (+6 more)

### Community 75 - "Profile"
Cohesion: 0.09
Nodes (39): apply(), channelOp(), defaultProfile(), knownCode(), Op, a, b, c (+31 more)

### Community 77 - "pico_capture.py"
Cohesion: 0.17
Nodes (13): build_parser(), chk(), cmd_block(), cmd_stream(), handle_chunk(), on_ready(), Fatal, load_sdk() (+5 more)

### Community 78 - "Channel"
Cohesion: 0.13
Nodes (15): Channel, duty_den, duty_num, enabled, initial_high, invert, mode, phase (+7 more)

### Community 79 - "Sweep.cpp"
Cohesion: 0.10
Nodes (28): cfgLock(), cfgUnlock(), nowUs(), SweepConfig, high_rpm, interval_us, low_rpm, mode (+20 more)

### Community 80 - "CompileRow"
Cohesion: 0.22
Nodes (9): CompileRow, bound, cycle, hallCount, hallCrc, name, vrBound, vrCam (+1 more)

### Community 81 - "edge_checks.py"
Cohesion: 0.19
Nodes (10): add_soak_options(), build_parser(), _fmt_t(), InputError, levels_check(), main(), read_edges(), _read_npy() (+2 more)

### Community 82 - "test_app_dispatch_diff.cpp"
Cohesion: 0.14
Nodes (33): addFaults(), compare(), Counter, mismatches, run, eol(), frameToken(), hasBrace() (+25 more)

### Community 83 - "AppState"
Cohesion: 0.10
Nodes (21): AppState, base_rpm, channel_mask, drop_count, generation, has_pattern, invert_mask, inverted (+13 more)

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
Nodes (17): GenHealth, age_ms, bound_ticks, count0, count1, edge, event, limit_ms (+9 more)

### Community 89 - "SigError"
Cohesion: 0.23
Nodes (8): check_key_bytes(), check_text_bytes(), compile_profile(), decode(), take(), SigError, _utf8(), validate()

### Community 90 - "measure_period.py"
Cohesion: 0.29
Nodes (8): build_parser(), find_rising_edges(), g(), InputError, main(), parse_number(), read_capture(), unit_of()

### Community 91 - "compile_expectations"
Cohesion: 0.15
Nodes (9): builtin_events fixture, Emit and check, Format, Rule, compile_expectations(), cycle_deg(), events_bytes(), vr_options() (+1 more)

### Community 92 - "siggen_core.cpp"
Cohesion: 0.13
Nodes (52): addr(), bad(), clearResults(), sg_abi_version(), sg_can_redo(), sg_can_undo(), sg_ch_get(), sg_channels() (+44 more)

### Community 93 - "string"
Cohesion: 0.08
Nodes (6): gcd_u32(), lcm_u32(), writePng(), main(), readLive(), readState()

### Community 94 - "NumEntry"
Cohesion: 0.09
Nodes (44): absl(), counts(), hasPoint(), maxIntDigits(), negative(), numBackspace(), numBegin(), numClear() (+36 more)

### Community 95 - "test_builtin_tables_golden.cpp"
Cohesion: 0.36
Nodes (7): crc32(), fmt(), keyChars(), legacyIndexOf(), main(), readFile(), render()

### Community 96 - "tools/capture"
Cohesion: 0.22
Nodes (8): block, Calling from WSL, edge_checks.py, Exit codes, Rules, Self-test, stream, tools/capture

### Community 97 - "golden_profiles"
Cohesion: 0.33
Nodes (8): channel(), golden_profiles(), ngc_runs(), profile(), raster_vectors(), selfcheck(), shift_vectors(), small_vectors()

### Community 98 - "Fake"
Cohesion: 0.07
Nodes (19): cmdText(), Fake, alloc_attempts, bad_emit, has_synth, hi, host, io (+11 more)

### Community 99 - "base_level"
Cohesion: 0.33
Nodes (3): base_level(), domain_level(), tooth_kinds()

### Community 100 - "Row"
Cohesion: 0.09
Nodes (24): ack(), diff(), keyOf(), label(), Row, calls, check_calls, check_store (+16 more)

### Community 102 - "main"
Cohesion: 0.11
Nodes (31): PatternDesc, builtin_index, channel_mask, handle, key, table, SavedShape, active (+23 more)

### Community 103 - "testSessionRows"
Cohesion: 0.18
Nodes (22): 2. `core/sig_edit/Session.h`, sessionCanRedo(), sessionCanUndo(), sessionDo(), sessionInit(), sessionLoad(), sessionRedo(), sessionUndo() (+14 more)

### Community 104 - "test_app_dispatch.cpp"
Cohesion: 0.16
Nodes (17): faults(), main(), makeSeg(), report(), Rng, s, rpick(), Seg (+9 more)

### Community 105 - "CmdPayload"
Cohesion: 0.10
Nodes (20): CmdPayload, key, name, read, save, sweep, text, val (+12 more)

### Community 106 - "SerialSession"
Cohesion: 0.16
Nodes (20): flushRun(), legacyOpcode(), legacySelectWheel(), legacySweep(), resetLine(), serialBegin(), SerialIo, ctx (+12 more)

### Community 107 - "test_app_text.cpp"
Cohesion: 0.18
Nodes (24): emitI32Line(), emitU32Line(), legacyPrintPattern(), isDigit(), isSpace(), parseLong32(), scanU32(), scanWord() (+16 more)

### Community 108 - "CmdType"
Cohesion: 0.10
Nodes (20): CmdType, CaptureStart, CaptureStop, DebugIsrCost, DebugStall, DeleteUser, LoadDsl, LoadStored (+12 more)

### Community 109 - "ref_world.cpp"
Cohesion: 0.08
Nodes (23): ioSleepMs(), dispatch_text(), emit_pattern_list(), enq(), enqName(), enqSweep(), legacy_opcode(), reset_line() (+15 more)

### Community 110 - "BoardCaps"
Cohesion: 0.17
Nodes (9): caps(), caps(), BoardCaps, capture_inputs, display_diag_mm, display_height, display_width, name (+1 more)

### Community 111 - "test_app_json.cpp"
Cohesion: 0.21
Nodes (20): ack(), dispatchJson(), jsonLoadDsl(), jsonSave(), jsonSelNamed(), jsonSweep(), decodeStr(), jsonFindKey() (+12 more)

### Community 112 - "frozen/cmd_dispatch.cpp"
Cohesion: 0.28
Nodes (12): ack(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow(), enqName(), enqVal(), findKey(), getId() (+4 more)

### Community 113 - "World"
Cohesion: 0.12
Nodes (15): World, alloc_attempts, enq_attempts, hi, in, json_out, next, now (+7 more)

### Community 114 - "test_ui_wave_raster.cpp"
Cohesion: 0.05
Nodes (88): floorDiv(), roundDiv(), sat32(), waveClamp(), waveColOf(), WaveDelta, angle_cdeg, freq_mhz (+80 more)

### Community 115 - "test_sig_codec_fuzz.cpp"
Cohesion: 0.31
Nodes (11): CountField, off, width, countFields(), decodeExact(), encodeHeap(), main(), mutate() (+3 more)

### Community 116 - "test_ui_wave_measure.cpp"
Cohesion: 0.06
Nodes (50): AlarmPlan, alarm_count, reload_count, valid, maxTicks(), minPeriodTicks(), minTicks(), periodAllowed() (+42 more)

### Community 117 - "PatternStorage.cpp"
Cohesion: 0.26
Nodes (11): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), listPatternsBounded(), loadCompiledCache(), loadDsl(), saveCompiledCache() (+3 more)

### Community 118 - "test_board_jc4827w543.cpp"
Cohesion: 0.12
Nodes (15): genLog(), ILog, checkRefusal(), main(), testLogPortCompiles(), testPinRulesAgainstTheOldFunction(), testSignalPinsAndCaps(), testSpotPins() (+7 more)

### Community 119 - "FakeLog"
Cohesion: 0.25
Nodes (4): FakeLog, writes, SerialStandIn, captured

### Community 120 - "tapText"
Cohesion: 0.26
Nodes (32): ui_update_saved(), rectOf(), checkpoint(), expectCmd(), expectNoCmd(), expectText(), expectTrue(), findLabel() (+24 more)

### Community 121 - "CallResult"
Cohesion: 0.17
Nodes (10): CallResult, status, text, CallStatus, NoMemory, NotFound, Ok, Undelivered (+2 more)

### Community 122 - "PatternInfo"
Cohesion: 0.25
Nodes (7): PatternInfo, degrees, key, label, slot_count, table, hostLegacyPattern()

### Community 123 - "EngErr"
Cohesion: 0.07
Nodes (16): EngErr, BadRpm, BadSlotCount, BufferOverflow, GpioFail, NoTable, NotInitialized, Ok (+8 more)

### Community 124 - "scenarios.cpp"
Cohesion: 0.15
Nodes (35): closePage(), drag(), flushedPerTickMax(), openPage(), wait(), anyLabel(), boxVal(), c16() (+27 more)

### Community 125 - "LogId"
Cohesion: 0.10
Nodes (20): LogId, ApplyFailed, BootStartFailed, IsrCost, IsrCostNeedsRunning, IsrCostNoAlarm, IsrCostStalled, NamedApplyFailed (+12 more)

### Community 127 - "idf_p4_waveshare10/main/main.c"
Cohesion: 0.08
Nodes (6): app_main(), backlight_on(), backlight_start(), lcd_start(), print_heap(), touch_start()

### Community 128 - "ExecBind.cpp"
Cohesion: 0.15
Nodes (20): builtinIndexOf(), clockOps(), describe(), E(), eApply(), eCycleStart(), eEdge(), eFreeze() (+12 more)

### Community 129 - "ValidationResult"
Cohesion: 0.40
Nodes (5): ValidationResult, message, ok, rule, src_offset

### Community 130 - "test_app_executor.cpp"
Cohesion: 0.19
Nodes (12): execInit(), execTick(), eq(), L(), Lg(), main(), makePorts(), Rig (+4 more)

### Community 131 - "tools/bench: driving the board and the scope from WSL"
Cohesion: 0.40
Nodes (4): One-time setup (WSL on Windows), Scope captures, Serial session, tools/bench: driving the board and the scope from WSL

### Community 132 - "HealthRaw"
Cohesion: 0.11
Nodes (18): engEdge(), engHealthPoll(), HealthRaw, age_ms, bound_ticks, count0, count1, edge (+10 more)

### Community 133 - "Health"
Cohesion: 0.09
Nodes (22): Health, age_ms, bound_ticks, count0, count1, edge, event, limit_ms (+14 more)

### Community 134 - "IPulseEngine"
Cohesion: 0.13
Nodes (4): engineOps(), liveFrom(), IPulseEngine, setLiveEngine()

### Community 135 - "fake_bus.cpp"
Cohesion: 0.12
Nodes (9): applyRpm(), commands(), describe(), drain(), readSaved(), readState(), readStored(), submit() (+1 more)

### Community 140 - "TelHooks.cpp"
Cohesion: 0.24
Nodes (13): live(), state(), tActiveDegrees(), tActivePatternKey(), tBaseRpm(), tChannelMask(), tCurrentRpm(), tCycleDurationUs() (+5 more)

### Community 141 - "ui_internal.h"
Cohesion: 0.32
Nodes (3): ui_base_register(), registerUiModules(), registerUiModules()

### Community 143 - "LogArgs"
Cohesion: 0.14
Nodes (17): LogArgs, flag, health, i0, i1, q0, q1, text (+9 more)

### Community 144 - "PatternDir"
Cohesion: 0.17
Nodes (11): PatternDir, candidate, cap_idx, cap_keys, clock, hooks, previous, scratch (+3 more)

### Community 145 - "PatternEntry"
Cohesion: 0.46
Nodes (5): PatternEntry, ChannelLeds(), HomeScreen(), PatternSelector(), RpmDial()

### Community 147 - "test_exec_log.cpp"
Cohesion: 0.18
Nodes (10): LogOps, ctx, execLogOps(), eq(), fmt(), H(), main(), s() (+2 more)

### Community 148 - "test_app_executor_diff.cpp"
Cohesion: 0.22
Nodes (7): managerTask(), ref16BootBlock(), ref16RunStream(), firstDiff(), frozenBody(), main(), parsePositive()

### Community 149 - "Eng"
Cohesion: 0.18
Nodes (11): Eng, degrees, frozen, hash, invert, rejects, rpm, running (+3 more)

### Community 150 - "Updates"
Cohesion: 0.20
Nodes (10): Updates, builtin_index, channel_mask, error, has, invert_mask, inverted, link (+2 more)

### Community 151 - "World"
Cohesion: 0.11
Nodes (17): Live, cycle_us, edge, rpm_now, readLive(), World, call_ok, live (+9 more)

### Community 152 - "run_fixtures.mjs"
Cohesion: 0.12
Nodes (27): abi, call(), counts, crcTable, cstr(), decl, editFx, eq() (+19 more)

### Community 153 - "test_wasm_surface.cpp"
Cohesion: 0.28
Nodes (21): sg_new(), argsOf(), callByName(), io(), isSigned(), loadRecordHex(), main(), mem() (+13 more)

### Community 154 - "audit.cpp"
Cohesion: 0.10
Nodes (40): audit(), auditTreeJson(), clean(), clsName(), collectTargets(), coordsOf(), findRoot(), findTabview() (+32 more)

### Community 156 - "makeScenario"
Cohesion: 0.33
Nodes (4): begin(), makeScenario(), Rng, s

### Community 157 - "testViewsRows"
Cohesion: 0.13
Nodes (22): 1. `core/sig_edit/Ops.h`, 3. `core/sig_edit/View.h` and `Tool.h`, 6. Reference and fixtures, Editor core contract v1, edit_ops fixture, Emit and check, Rule, What the rows cover (+14 more)

### Community 158 - "fixtures.mjs"
Cohesion: 0.13
Nodes (16): pageOps, sessions, fromHex(), goldenDir, here, opsFixture, profileFixture, root (+8 more)

### Community 159 - "ui_keypad.cpp"
Cohesion: 0.11
Nodes (18): KeypadReq, caption, ctx, decimals, initial, max, min, unit (+10 more)

### Community 160 - "ui_picker.cpp"
Cohesion: 0.13
Nodes (27): InvertFn, PatternFn, PickerCfg, builtin_active, saved, stored, RpmFn, RunFn (+19 more)

### Community 161 - "FakeClock"
Cohesion: 0.33
Nodes (3): FakeClock, ms, us

### Community 162 - "_candidate"
Cohesion: 0.22
Nodes (8): _candidate(), clone(), domain_edges(), edges_of_level(), fine_mask(), level_without_phase(), pool_used(), windows_too_fine()

### Community 163 - "builtin_tables fixture"
Cohesion: 0.40
Nodes (4): builtin_tables fixture, Check and regenerate, Format, Rule

### Community 165 - "test_dsl_validator.cpp"
Cohesion: 0.21
Nodes (21): validate(), failingRule(), main(), run_all(), test_ok_60_2_cam(), test_rule_10_empty_ast(), test_rule_11_source_too_long(), test_rule_12_duplicate_wheel() (+13 more)

### Community 166 - "main.js"
Cohesion: 0.15
Nodes (21): currentTool(), drawLane(), drawPreview(), laneLevels(), lanePoints(), laneTemplate, panels, previewEl (+13 more)

### Community 167 - "selfcheck"
Cohesion: 0.16
Nodes (17): all_golden(), base_profiles(), check_fixtures(), conversion_cases(), _cyclic_close(), drag_rows(), expected_files(), gold() (+9 more)

### Community 169 - "_fail"
Cohesion: 0.17
Nodes (18): _bool(), compact(), _digits(), _fail(), _hex4(), _index(), json_status(), _name_of() (+10 more)

### Community 170 - "test_ui_stepper.cpp"
Cohesion: 0.16
Nodes (17): stepApply(), stepBegin(), Stepper, max, min, repeats, value, stepSize() (+9 more)

### Community 172 - "Metrics"
Cohesion: 0.11
Nodes (18): isqrt64(), Metrics, design_px_per_mm_x100, edge, font_body, font_label, font_value, gap (+10 more)

### Community 173 - "test_sig_json.cpp"
Cohesion: 0.09
Nodes (33): Emit and check, profile_json fixture, Rule, Canonical text, `core/sig_codec/ProfileJson.h`, Fixture, Profile interchange JSON v1, emitAll() (+25 more)

### Community 174 - "check_ports_purity.py"
Cohesion: 0.14
Nodes (12): _const_ok(), p9_inline_extern(), compile_header(), data_definitions(), _is_data(), main(), run_scan(), run_selftest() (+4 more)

### Community 175 - "record"
Cohesion: 0.12
Nodes (19): Assertion, id, msg, ok, beginScenario(), boot(), drawsSomething(), endScenario() (+11 more)

### Community 176 - "Session"
Cohesion: 0.27
Nodes (7): apply(), drag(), jhex(), op(), rec(), Session, session()

### Community 177 - "OpCode"
Cohesion: 0.13
Nodes (15): OpCode, EdgeMove, PaintLevel, RunDelete, RunInsert, RunSet, SetDuty, SetEnabled (+7 more)

### Community 178 - "lvgl/main.cpp"
Cohesion: 0.19
Nodes (6): fields(), main(), readLines(), trim(), Scenario, name

### Community 179 - "compileProfile"
Cohesion: 0.08
Nodes (43): emitChannel(), boundary(), compileProfile(), compileWorkBound(), genTeeth(), genWindows(), siftDown(), Sink (+35 more)

### Community 180 - "spike_screen.c"
Cohesion: 0.13
Nodes (13): disp_event_cb(), make_label(), measure_timer_cb(), second_timer_cb(), spike_screen_cfg_t, spike_screen_create(), spike_screen_measure_done(), spike_screen_measure_start() (+5 more)

### Community 181 - "@playwright/test"
Cohesion: 0.15
Nodes (12): @playwright/test, description, devDependencies, @playwright/test@1.66.0, name, private, scripts, start (+4 more)

### Community 182 - "json_rows"
Cohesion: 0.29
Nodes (5): rej(), O, surface_rows(), p(), r()

### Community 183 - "view"
Cohesion: 0.27
Nodes (11): deg_text(), domain_degrees(), hit_edge(), mdeg_from_units(), op_rows(), same(), session_drag(), snap_units() (+3 more)

### Community 184 - "helpers.mjs"
Cohesion: 0.47
Nodes (10): act(), clickOne(), driveControls(), driveOp(), opCalls(), pair(), pair2(), setCheck() (+2 more)

### Community 186 - "screen_sweep.cpp"
Cohesion: 0.11
Nodes (18): cell(), close_sweep_panel(), on_sweep_back(), on_sweep_stop(), plain_cell(), Row, kRowAct, kRowBar (+10 more)

### Community 187 - "Session"
Cohesion: 0.22
Nodes (9): Session, cap, count, first, hist, pos, revision, scratch (+1 more)

### Community 188 - ".printf"
Cohesion: 0.14
Nodes (11): testGoldenOnReference(), main(), buildItems(), compareOne(), lv_dropdown_set_options(), lv_obj_t, unused, setRegistered() (+3 more)

### Community 189 - "buildPanels"
Cohesion: 0.47
Nodes (9): buildPanels(), button(), checkbox(), el(), labelled(), opt(), rebuildRuns(), select() (+1 more)

### Community 190 - "input_refusal.spec.mjs"
Cohesion: 0.25
Nodes (7): openBytes(), saveBytes(), base, DEG, expectRefused(), fields, WHOLE

### Community 191 - "wasm/build.sh"
Cohesion: 0.42
Nodes (8): build_to(), export_list(), have_emxx(), inputs_hash(), LC_ALL, build.sh script, sha_of(), version_ok()

### Community 192 - "serve.mjs"
Cohesion: 0.25
Nodes (4): port, root, server, types

### Community 193 - "Guarded"
Cohesion: 0.25
Nodes (6): Guarded, mid, p, post, pre, scratch

### Community 194 - "main"
Cohesion: 0.29
Nodes (7): ClockOps, ctx, EngineOps, ctx, PatternOps, ctx, main()

### Community 195 - "FakeEngine"
Cohesion: 0.10
Nodes (13): FakeEngine, a_deg, a_rpm, a_slots, a_table, freeze, h, inv (+5 more)

### Community 196 - "view.js"
Cohesion: 0.43
Nodes (6): doOp(), wirePanel(), mdegOfTyped(), PLOT_W, typedNumber(), wholeOfTyped()

### Community 197 - "refresh"
Cohesion: 0.48
Nodes (7): hex8(), openFile(), redo(), refresh(), saveFile(), start(), undo()

### Community 199 - "json_rows"
Cohesion: 0.14
Nodes (9): _channel_json(), json_rows(), acc(), _jstr(), longest_text_bound(), profile_to_json(), summary(), summary_text() (+1 more)

### Community 200 - "Load"
Cohesion: 0.40
Nodes (5): Load, Applied, CompileFailed, NotAdopted, Refused

### Community 201 - "core.js"
Cohesion: 0.40
Nodes (4): FIELD, loadModule(), OP, REQUIRED

### Community 202 - ".applyR"
Cohesion: 0.25
Nodes (3): TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::startR(), TableCkpGenerator::stopR()

### Community 203 - "dependencies"
Cohesion: 0.14
Nodes (13): dependencies, espressif/esp_lcd_jd9365, espressif/esp_lcd_touch, espressif/esp_lcd_touch_gt911, espressif/esp_lvgl_port, idf, lvgl/lvgl, version (+5 more)

### Community 204 - "run_sim.sh"
Cohesion: 0.83
Nodes (3): notrun(), run_sim.sh script, val()

### Community 205 - "loop_b.sh"
Cohesion: 0.83
Nodes (3): finish(), last_line(), loop_b.sh script

### Community 207 - "dependencies"
Cohesion: 0.14
Nodes (13): dependencies, espressif/esp_lcd_st77916, espressif/esp_lcd_touch, espressif/esp_lcd_touch_gt911, espressif/esp_lvgl_port, idf, lvgl/lvgl, version (+5 more)

### Community 209 - "Tk"
Cohesion: 0.15
Nodes (13): Tk, TArr, TArrEnd, TColon, TComma, TEnd, TFalse, TNull (+5 more)

### Community 210 - "SensorType"
Cohesion: 0.15
Nodes (13): Sensor, polarity, ref, type, SensorType, Hall, Optical, Vr (+5 more)

### Community 211 - "W"
Cohesion: 0.39
Nodes (11): element(), indexNum(), W, out, pool, x, walkChannel(), walkChannels() (+3 more)

### Community 212 - "fault"
Cohesion: 0.17
Nodes (12): capFetch(), capStart(), engSetRpm(), engStart(), engStop(), fault(), nvsSetInvert(), nvsSetKey() (+4 more)

### Community 213 - "Field"
Cohesion: 0.18
Nodes (11): Field, FDuty, FEdges, FInitial, FInvert, FMode, FPhase, FPolarity (+3 more)

### Community 214 - "TableInfo"
Cohesion: 0.20
Nodes (10): TableInfo, channel_mask, degrees, seq, slot_count, valid, readActiveTable(), app_bus::readActiveTable() (+2 more)

### Community 215 - "DslTokenType"
Cohesion: 0.20
Nodes (10): DslTokenType, TOK_COLON, TOK_COMMA, TOK_EOF, TOK_ERROR, TOK_FRACTION, TOK_INT, TOK_INT_SUFFIXED (+2 more)

### Community 216 - "Row"
Cohesion: 0.20
Nodes (10): Row, kRowCanvas, kRowCount, kRowGapA, kRowGapB, kRowGapC, kRowHead, kRowRead1 (+2 more)

### Community 217 - "Sink"
Cohesion: 0.31
Nodes (5): Sink, cap, n, p, write

### Community 218 - "NumField"
Cohesion: 0.22
Nodes (8): on_field_changed(), NumField, caption, max, min, unit, value, value_lbl

### Community 219 - "Cycle 19 ESP-IDF spikes (Phase 2, Track P)"
Cohesion: 0.22
Nodes (8): Build front-end, Commands, Cycle 19 ESP-IDF spikes (Phase 2, Track P), Restoring the S3 after the spike, Results, S3 spike: what it does to the board, S3 start-up (D13), Serial lines (plan 5.6)

### Community 220 - "U32Vec"
Cohesion: 0.19
Nodes (9): L32Vec, in, ok, value, U32Vec, end, in, ok (+1 more)

### Community 221 - "CaptureState"
Cohesion: 0.25
Nodes (8): CaptureState, armed, done, edges, levels, pin, target_revs, timestamps

### Community 222 - "VrRow"
Cohesion: 0.25
Nodes (8): VrRow, bound, count, crc, name, status, vrCam, vrCkp

### Community 223 - "test_ui_metrics.cpp"
Cohesion: 0.46
Nodes (7): checkBoard(), main(), testBoardsInTheTree(), testCompactTable(), testDensity(), testExpandedTable(), testHeadlessIsTheCompactTable()

### Community 224 - "Area"
Cohesion: 0.29
Nodes (6): flushedAreas(), Area, x1, x2, y1, y2

### Community 225 - "SavedEntry"
Cohesion: 0.33
Nodes (6): SavedEntry, channel_mask, degrees, key, reserved, slot_count

### Community 226 - "Lx"
Cohesion: 0.33
Nodes (6): Lx, b, e, i, n, s

### Community 228 - "flash_spike.sh"
Cohesion: 0.67
Nodes (5): die(), p4_rev_check(), p4_rev_range(), s3_main_check(), flash_spike.sh script

### Community 229 - "verify_s3_regions.sh"
Cohesion: 0.60
Nodes (5): die(), image_ok(), s3_main_check(), same(), verify_s3_regions.sh script

### Community 230 - "runForked"
Cohesion: 0.33
Nodes (5): finishChild(), runForked(), trace(), alarm, body()

### Community 231 - "OpText"
Cohesion: 0.33
Nodes (4): OpText, bytes, null, readLines()

### Community 232 - "PixelMem"
Cohesion: 0.40
Nodes (5): pixelAlloc(), PixelMem, Any, External, Internal

### Community 233 - "ui_keypad.cpp"
Cohesion: 0.60
Nodes (3): close_keypad(), on_key(), refresh_display()

### Community 234 - "SignalPins"
Cohesion: 0.40
Nodes (5): SignalPins, cam1_out, cam2_out, capture_in, ckp_out

### Community 235 - "Cursor"
Cohesion: 0.50
Nodes (4): Cursor, kCurA, kCurB, kNone

### Community 236 - "build_spikes.sh"
Cohesion: 0.83
Nodes (3): project_dir(), result(), build_spikes.sh script

### Community 237 - "engApply"
Cohesion: 0.50
Nodes (4): engApply(), fnv(), ownTable(), stepBoundary()

### Community 238 - "Built"
Cohesion: 0.50
Nodes (4): Built, brace, pos, sc

### Community 241 - "PatternFriendlyName"
Cohesion: 0.67
Nodes (3): PatternFriendlyName, friendly, key

## Knowledge Gaps
- **1155 isolated node(s):** `kRowHead`, `kRowGapA`, `kRowMode`, `kRowGapB`, `kRowCards` (+1150 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 2007 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **33 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `NdjsonProtocol` connect `.encode` to `AppNav.kt`, `NdjsonProtocolTest`, `ConnectionViewModel`, `TcpClient.kt`, `CustomBuilderScreen.kt`?**
  _High betweenness centrality (0.050) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Profile` (e.g. with `6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)` and `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)`) actually correct?**
  _`Profile` has 2 INFERRED edges - model-reasoned connections that need verification._
- **What connects `kRowHead`, `kRowGapA`, `kRowMode` to the rest of the system?**
  _1155 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `test_dsl_lexer.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.07062146892655367 - nodes in this community are weakly interconnected._
- **Why does `Format` connect `siggen_core.cpp` to `ProfileJson.cpp`, `default_profile`, `json_rows`, `Profile`, `test_sig_json.cpp`, `validateProfile`, `test_wasm_surface.cpp`, `compile_expectations`, `testViewsRows`?**
  _High betweenness centrality (0.037) - this node is a cross-community bridge._
- **Are the 7 inferred relationships involving `TableCkpGenerator` (e.g. with `.cycleDurationUs()` and `.cycleStartUs()`) actually correct?**
  _`TableCkpGenerator` has 7 INFERRED edges - model-reasoned connections that need verification._
- **Should `Android DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.07624113475177305 - nodes in this community are weakly interconnected._