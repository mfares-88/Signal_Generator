# Graph Report - 00.Signal_Generator  (2026-12-17)

## Corpus Check
- 364 files · ~311,312 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 64 file(s) not represented in the graph (top: .log 23, .xml 17, (none) 9)

## Summary
- 4829 nodes · 10900 edges · 209 communities (184 shown, 25 thin omitted)
- Extraction: 88% EXTRACTED · 12% INFERRED · 0% AMBIGUOUS · INFERRED: 1314 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `1c2a0ef6`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- test_dsl_lexer.cpp
- Android DSL Compiler
- Control Queue Messages
- display_jc4827w543.cpp
- DiscoveryManager
- exec_ports_esp.cpp
- AdvancedScreen.kt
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
- Orchestration Skill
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
- sig_golden_profiles.h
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
- board.h
- test_app_json.cpp
- frozen/cmd_dispatch.cpp
- World
- DeviceRepository.kt
- test_sig_codec_fuzz.cpp
- Writer
- PatternStorage.cpp
- test_gen_log.cpp
- FakeLog
- harness.cpp
- CallResult
- PatternInfo
- EngErr
- ConnPhase
- LogId
- os
- PatternDesc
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
- HomeScreen.kt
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
- Root
- FakeClock
- reference_edit.py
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
- string
- record
- Session
- OpCode
- lvgl/main.cpp
- compileProfile
- Row
- @playwright/test
- json_rows
- view
- helpers.mjs
- base_profiles
- Paint
- Session
- LittleFSInit.cpp
- buildPanels
- input_refusal.spec.mjs
- wasm/build.sh
- serve.mjs
- Guarded
- main
- Validator.cpp
- view.js
- refresh
- test_dsl_profile_parity.cpp
- FakeLog
- Load
- core.js
- edit_ops fixture
- profile_json fixture
- run_sim.sh
- loop_b.sh
- scenarios
- nextStep

## God Nodes (most connected - your core abstractions)
1. `Profile` - 96 edges
2. `TableCkpGenerator` - 88 edges
3. `Fake` - 56 edges
4. `Fake` - 48 edges
5. `Host` - 44 edges
6. `4. WASM surface — `wasm_abi.json`, `adapters/wasm/siggen_core.cpp`` - 43 edges
7. `tr()` - 41 edges
8. `NdjsonProtocol` - 40 edges
9. `BuilderState` - 39 edges
10. `Run` - 39 edges

## Surprising Connections (you probably didn't know these)
- `4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15)` --references--> `Settings`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/Executor.h
- `4. WASM surface — `wasm_abi.json`, `adapters/wasm/siggen_core.cpp`` --references--> `sg_abi_version()`  [INFERRED]
  contracts/editor/README.md → adapters/wasm/siggen_core.cpp
- `4. WASM surface — `wasm_abi.json`, `adapters/wasm/siggen_core.cpp`` --references--> `sg_new()`  [INFERRED]
  contracts/editor/README.md → adapters/wasm/siggen_core.cpp
- `5. Studio page — control ids and view numbers` --references--> `sg_new()`  [INFERRED]
  contracts/editor/README.md → adapters/wasm/siggen_core.cpp
- `Format` --references--> `sg_new()`  [INFERRED]
  contracts/fixtures/edit_ops/README.md → adapters/wasm/siggen_core.cpp

## Import Cycles
- None detected.

## Communities (209 total, 25 thin omitted)

### Community 0 - "test_dsl_lexer.cpp"
Cohesion: 0.06
Nodes (55): DslTokenType, TOK_COLON, TOK_COMMA, TOK_EOF, TOK_ERROR, TOK_FRACTION, TOK_INT, TOK_INT_SUFFIXED (+47 more)

### Community 1 - "Android DSL Compiler"
Cohesion: 0.06
Nodes (31): SettingsStore, Keys, cmd_emit_catalog(), acceptClient(), beginStaJoin(), buildAndSendTelemetry(), deriveApIdentity(), emitLinkFrame() (+23 more)

### Community 2 - "Control Queue Messages"
Cohesion: 0.04
Nodes (31): TableCkpGenerator, _bundle, _bundle_mask, _bundle_width, _cycle_duration_us, _cycle_start_us, _edge_counter, _home_core (+23 more)

### Community 3 - "display_jc4827w543.cpp"
Cohesion: 0.09
Nodes (8): my_disp_flush(), my_print(), my_touchpad_read(), pick_display_rotation(), pixelFree(), uiRuntimeStart(), TableCkpGenerator::TableCkpGenerator(), heap_caps_free()

### Community 4 - "DiscoveryManager"
Cohesion: 0.13
Nodes (3): DiscoveryManager, DiscoveryListener, DiscoveredDevice

### Community 5 - "exec_ports_esp.cpp"
Cohesion: 0.04
Nodes (20): captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureLoopbackTick(), CaptureState, armed, done, edges (+12 more)

### Community 6 - "AdvancedScreen.kt"
Cohesion: 0.08
Nodes (9): DeviceState, AdvancedScreen(), ConnectionScreen(), DiscoveryCard(), ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard() (+1 more)

### Community 7 - "RPM Keypad UI"
Cohesion: 0.13
Nodes (11): build.sh script, Build headless / CI, SignalGen Companion — Android App, Install on device, On-device verification deferred — requires physical phone + board, Prerequisites, Run unit tests, SignalGen Companion — Android App (+3 more)

### Community 8 - "AppState"
Cohesion: 0.14
Nodes (29): AppNotes, dsl_error, generation, loopback_error, copyCut(), notesInit(), notesSetDslError(), notesSetLoopbackError() (+21 more)

### Community 9 - ".encode"
Cohesion: 0.20
Nodes (27): NdjsonProtocol, Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame, ForgetWifiFrame (+19 more)

### Community 10 - "test_ui_registry.cpp"
Cohesion: 0.09
Nodes (36): UiClass, Compact, Expanded, Headless, offered(), offeredAt(), offeredCount(), registerScreen() (+28 more)

### Community 11 - "NvsStore.cpp"
Cohesion: 0.11
Nodes (28): begin(), commitAndClose(), flushPendingRpm(), getInvertMask(), getPatternKey(), getRpm(), getSweep(), HandleStore (+20 more)

### Community 12 - "Device Repository"
Cohesion: 0.23
Nodes (19): dslCompile(), dslFree(), freeProgramAst(), countBitSet(), expectLane(), main(), run_all(), test_cam_positions_not_reversed() (+11 more)

### Community 13 - "Scenario"
Cohesion: 0.05
Nodes (41): Scenario, boot_high, boot_interval, boot_invert, boot_key_idx, boot_key_kind, boot_low, boot_mode (+33 more)

### Community 14 - "ConnectionViewModel"
Cohesion: 0.09
Nodes (3): ScanResultEntry, DeviceRepository, ConnectionViewModel

### Community 15 - "world16.cpp"
Cohesion: 0.08
Nodes (40): capFetch(), capStart(), engApply(), engFreeze(), engSetInvert(), engSetRpm(), engStart(), engStop() (+32 more)

### Community 16 - "WheelDef"
Cohesion: 0.08
Nodes (27): DslAngularEntry, degrees, DslRunEntry, suffix, value, ProgramAst, wheels, Rotation (+19 more)

### Community 17 - "NVS Storage"
Cohesion: 0.11
Nodes (14): ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, _lastLevel (+6 more)

### Community 18 - "TcpClient.kt"
Cohesion: 0.11
Nodes (5): TcpClient, State, CONNECTED, CONNECTING, DISCONNECTED

### Community 19 - "ProvisioningManager"
Cohesion: 0.06
Nodes (10): ProvisioningManager, ApState, BOUND, IDLE, LOST, REQUESTING, UNAVAILABLE, NetworkCallback (+2 more)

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
Cohesion: 0.08
Nodes (27): 10. Key Concepts Glossary, 1. The Big Picture — What Does This Project Do?, 2. Top-Level System Diagram, 3. The Command Queue — The Heart of the System, 4.1 `lib/ckp_gen/` — The Signal Generator Engine, 4.2 `lib/patterns/` — The Pattern Library, 4.3 `lib/dsl/` — The Custom Pattern Language, 4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15) (+19 more)

### Community 24 - "test_measure_period.py"
Cohesion: 0.08
Nodes (28): check_includes_resolve(), check_sections(), _const_ok(), first_line(), line_of(), main(), p10(), p11() (+20 more)

### Community 25 - "reference_model.py"
Cohesion: 0.14
Nodes (9): add_vr_lines(), check_events(), events_from_levels(), expand(), mask_splits_vr_pair(), shift_levels(), shift_lines(), shift_result() (+1 more)

### Community 26 - "app_bus.cpp"
Cohesion: 0.08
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
Cohesion: 0.06
Nodes (10): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), MeasurementPanel(), MeasureRow(), slotToX() (+2 more)

### Community 31 - "Exec"
Cohesion: 0.07
Nodes (33): appendBounded(), Exec, active, cfg_rpm, fault_stop, has_active, health, inverted (+25 more)

### Community 32 - "AppHost.cpp"
Cohesion: 0.07
Nodes (10): appHostJson(), appHostSerial(), hostReadState(), JsonSink, makeHost(), SerialLog, serialCliBegin(), serialCliPoll() (+2 more)

### Community 33 - "Android Build Outcome"
Cohesion: 0.10
Nodes (3): MainActivity, SignalGenTheme(), WaveformColors

### Community 34 - "ProfileJson.cpp"
Cohesion: 0.06
Nodes (63): checkNumber(), checkString(), copyText(), decodeStr(), element(), Field, FDuty, FEdges (+55 more)

### Community 35 - "AppNav.kt"
Cohesion: 0.07
Nodes (8): AppNav(), BottomBar(), ConnectionChip(), Dest, Advanced, Connection, Custom, Home

### Community 36 - "Orchestration Skill"
Cohesion: 0.18
Nodes (13): pixelAlloc(), pixelAlloc(), canonicalizeBuffer(), dslCompileAst(), expandWheel(), gcd_u32(), heap_caps_malloc(), lcm_u32() (+5 more)

### Community 37 - "PatternRef"
Cohesion: 0.08
Nodes (28): 4.7 `lib/ckp_capture/` — Signal Capture (Input Recording), loopbackEnable(), PatternRef, channel_mask, degrees, name_key, rpm_scaler, slot_count (+20 more)

### Community 38 - "ExecPorts"
Cohesion: 0.08
Nodes (27): CaptureOps, ctx, DiagOps, ctx, DslOps, ctx, execCommand(), ExecPorts (+19 more)

### Community 39 - "main.cpp"
Cohesion: 0.10
Nodes (30): Deps, apply_pending_updates(), create_main_screen(), pending_lock(), pending_unlock(), send_invert(), send_pattern(), send_rpm() (+22 more)

### Community 40 - "screen_wave.cpp"
Cohesion: 0.19
Nodes (19): close_wave_panel(), on_wave_back(), on_wave_drag(), on_wave_live_tick(), on_wave_pause(), on_wave_tick(), on_wave_zoom_in(), on_wave_zoom_out() (+11 more)

### Community 41 - "Run"
Cohesion: 0.19
Nodes (3): engErrText(), applyFailText(), Run

### Community 42 - "Pattern Storage"
Cohesion: 0.29
Nodes (9): dependencies, opencode-antigravity-auth@^1.3.0, opencode-gemini-auth@^1.3.7, repomix@^1.15.0, sub-agents-mcp@^0.5.1, opencode-antigravity-auth, opencode-gemini-auth, repomix (+1 more)

### Community 43 - "test_sig_table_events.cpp"
Cohesion: 0.06
Nodes (75): 6.1 `core/sig_model/Status.h`, 6.2 Angle, event, normal form (`Angle.h`, `EdgeEvent.h`), 6.3 Event-list functions (`core/sig_compile/Events.h`), 6.5 Level functions — what each mode means, 6.6 Profile compiler (`core/sig_compile/Compile.h`), 6.7 VR derivation (`addVrLines`), Signal model contract v1, addVrLines() (+67 more)

### Community 44 - "SavedList"
Cohesion: 0.16
Nodes (28): savedAdd(), savedBegin(), SavedEntry, channel_mask, degrees, key, reserved, slot_count (+20 more)

### Community 45 - "Android Home Screen"
Cohesion: 0.31
Nodes (6): main(), test_friendly_name_lookup(), test_legacy_index_out_of_range(), test_legacy_index_sixty_minus_two(), test_legacy_index_zero(), test_with_cam_channel_masks()

### Community 46 - "Connection Screen"
Cohesion: 0.20
Nodes (10): GapPosition, GAP_AT_END, GAP_AT_START, SignalConfig, gapLvl, gapPos, nMiss, nTeeth (+2 more)

### Community 47 - "test_sig_vr.cpp"
Cohesion: 0.06
Nodes (68): CompileInfo, count, cycle_deg, CompileOptions, vr_cam, vr_ckp, VrPair, Ckp (+60 more)

### Community 48 - "TableCkpGenerator.cpp"
Cohesion: 0.08
Nodes (15): TableCkpGenerator::armTimer(), TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::failStop(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::getReverse() (+7 more)

### Community 49 - "StoredList"
Cohesion: 0.06
Nodes (60): storedAdopt(), storedBegin(), storedFind(), storedInit(), StoredList, active, count, full (+52 more)

### Community 50 - "ui_widgets.cpp"
Cohesion: 0.11
Nodes (29): close_sweep_panel(), on_sweep_apply(), on_sweep_back(), on_sweep_live_tick(), on_sweep_stop(), open_sweep_panel(), sweep_open(), open_wave_panel() (+21 more)

### Community 51 - "run_pipeline.sh"
Cohesion: 0.22
Nodes (18): board_build(), c_stop(), emit_line(), first_line_fixed(), first_line_re(), hash_stream(), last_nonempty(), pio_fail_msg() (+10 more)

### Community 52 - "stdint"
Cohesion: 0.08
Nodes (9): ProgramAst, PatternFriendlyName, friendly, key, IClock, ILog, IGenerator, lv_obj_t (+1 more)

### Community 53 - "TableCkpGenerator"
Cohesion: 0.09
Nodes (8): TableCkpGenerator, TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::isRunning(), TableCkpGenerator::setInverted()

### Community 54 - "validateProfile"
Cohesion: 0.08
Nodes (49): Rules for every operation, Canonical text, `core/sig_codec/ProfileJson.h`, Fixture, Order inside the walk (G1a), Profile interchange JSON v1, `profileFromJson`, 6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`) (+41 more)

### Community 55 - "test_sig_compile.cpp"
Cohesion: 0.13
Nodes (42): compileWorkBound(), cycleDegrees(), makeRun(), base(), buildGolden(), miss(), sym(), at() (+34 more)

### Community 56 - "test_nvs_schema.cpp"
Cohesion: 0.08
Nodes (38): Action, Current, Migrate, Newer, Stamp, Untouched, decide(), settle() (+30 more)

### Community 57 - "test_sig_model.cpp"
Cohesion: 0.19
Nodes (25): baseProfile(), eqBoth(), goldenH(), main(), missCh(), setBytes(), symCh(), testAngleProperties() (+17 more)

### Community 58 - "Scenario"
Cohesion: 0.06
Nodes (40): runJson(), runSerial(), runSerialPos(), refSerialLegacyIdx(), refSerialReset(), begin(), finish(), runJson() (+32 more)

### Community 59 - "CustomBuilderScreen.kt"
Cohesion: 0.15
Nodes (17): AddRowButton(), ApplyStep(), buildLanes(), ChannelsStep(), CharCounterRow(), CustomBuilderScreen(), labelFor(), NavBar() (+9 more)

### Community 61 - "screen_home.cpp"
Cohesion: 0.20
Nodes (20): apply_channel_leds(), build_home_tab(), builtin_label(), current_pattern_row(), home_apply(), load_stored_row(), on_arc_changed(), on_invert_clicked() (+12 more)

### Community 62 - "Status"
Cohesion: 0.07
Nodes (30): Status, BadArgument, BadDuty, BadEdges, BadEvents, BadKey, BadMode, BadRuns (+22 more)

### Community 67 - "test_period_handoff.cpp"
Cohesion: 0.06
Nodes (58): AlarmPlan, alarm_count, reload_count, valid, maxTicks(), minPeriodTicks(), minTicks(), periodAllowed() (+50 more)

### Community 68 - "test_ui_picker.cpp"
Cohesion: 0.06
Nodes (37): ciLower(), ciSubstr(), isWordBoundary(), pickBuild(), pickFind(), PickItem, alt, index (+29 more)

### Community 73 - "Dispatch.cpp"
Cohesion: 0.27
Nodes (28): callCmd(), dispatchText(), dupText(), emitCat(), emitErr(), emitOk(), emitPatternList(), emitStr() (+20 more)

### Community 74 - "sig_golden_profiles.h"
Cohesion: 0.15
Nodes (18): interesting(), poolFullProfile(), randomOp(), randomStart(), appendUtf8(), FixtureRecord, bytes, length (+10 more)

### Community 75 - "Profile"
Cohesion: 0.08
Nodes (54): emitAll(), emitChannel(), profileToJson(), apply(), channelOp(), defaultProfile(), knownCode(), Op (+46 more)

### Community 77 - "pico_capture.py"
Cohesion: 0.17
Nodes (13): build_parser(), chk(), cmd_block(), cmd_stream(), handle_chunk(), on_ready(), Fatal, load_sdk() (+5 more)

### Community 78 - "Channel"
Cohesion: 0.08
Nodes (28): Channel, duty_den, duty_num, enabled, initial_high, invert, mode, phase (+20 more)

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
Cohesion: 0.20
Nodes (21): compare(), Counter, mismatches, run, hasBrace(), hexOf(), inputOf(), joinCmds() (+13 more)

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
Nodes (48): addr(), bad(), clearResults(), sg_abi_version(), sg_can_redo(), sg_can_undo(), sg_ch_get(), sg_channels() (+40 more)

### Community 93 - "string"
Cohesion: 0.09
Nodes (9): ILog, writePng(), main(), checkRefusal(), main(), testLogPortCompiles(), testPinRulesAgainstTheOldFunction(), testSignalPinsAndCaps() (+1 more)

### Community 94 - "NumEntry"
Cohesion: 0.09
Nodes (44): absl(), counts(), hasPoint(), maxIntDigits(), negative(), numBackspace(), numBegin(), numClear() (+36 more)

### Community 95 - "test_builtin_tables_golden.cpp"
Cohesion: 0.40
Nodes (8): crc32(), fmt(), keyChars(), legacyIndexOf(), main(), readFile(), render(), validate()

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
Cohesion: 0.20
Nodes (19): D(), dirAdopt(), dirCaptureStopAndRegister(), dirCompile(), dirDiscard(), dirDropPrevious(), dirLastError(), fillSaved() (+11 more)

### Community 103 - "testSessionRows"
Cohesion: 0.13
Nodes (27): 2. `core/sig_edit/Session.h`, sessionCanRedo(), sessionCanUndo(), sessionDo(), sessionInit(), sessionLoad(), sessionRedo(), sessionUndo() (+19 more)

### Community 104 - "test_app_dispatch.cpp"
Cohesion: 0.16
Nodes (17): faults(), main(), makeSeg(), report(), Rng, s, rpick(), Seg (+9 more)

### Community 105 - "CmdPayload"
Cohesion: 0.10
Nodes (20): CmdPayload, key, name, read, save, sweep, text, val (+12 more)

### Community 106 - "SerialSession"
Cohesion: 0.17
Nodes (19): flushRun(), legacyOpcode(), legacySelectWheel(), legacySweep(), resetLine(), serialBegin(), SerialIo, ctx (+11 more)

### Community 107 - "test_app_text.cpp"
Cohesion: 0.13
Nodes (24): equalsNoCase(), isKnownTextWord(), isAlpha(), isDigit(), isSpace(), parseLong32(), scanU32(), scanWord() (+16 more)

### Community 108 - "CmdType"
Cohesion: 0.10
Nodes (20): CmdType, CaptureStart, CaptureStop, DebugIsrCost, DebugStall, DeleteUser, LoadDsl, LoadStored (+12 more)

### Community 109 - "ref_world.cpp"
Cohesion: 0.07
Nodes (23): ioSleepMs(), dispatch_text(), emit_pattern_list(), enq(), enqName(), enqSweep(), legacy_opcode(), reset_line() (+15 more)

### Community 110 - "board.h"
Cohesion: 0.08
Nodes (27): caps(), caps(), uiClassFor(), BoardCaps, capture_inputs, display_diag_mm, display_height, display_width (+19 more)

### Community 111 - "test_app_json.cpp"
Cohesion: 0.21
Nodes (20): ack(), dispatchJson(), jsonLoadDsl(), jsonSave(), jsonSelNamed(), jsonSweep(), decodeStr(), jsonFindKey() (+12 more)

### Community 112 - "frozen/cmd_dispatch.cpp"
Cohesion: 0.28
Nodes (12): ack(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow(), enqName(), enqVal(), findKey(), getId() (+4 more)

### Community 113 - "World"
Cohesion: 0.12
Nodes (15): World, alloc_attempts, enq_attempts, hi, in, json_out, next, now (+7 more)

### Community 115 - "test_sig_codec_fuzz.cpp"
Cohesion: 0.23
Nodes (14): statusName(), CountField, off, width, countFields(), decodeExact(), encodeHeap(), main() (+6 more)

### Community 116 - "Writer"
Cohesion: 0.33
Nodes (13): emitI32Line(), emitU32Line(), legacyPrintPattern(), wChar(), wI32(), wInit(), Writer, buf (+5 more)

### Community 117 - "PatternStorage.cpp"
Cohesion: 0.21
Nodes (11): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), listPatternsBounded(), loadCompiledCache(), loadDsl(), saveCompiledCache() (+3 more)

### Community 118 - "test_gen_log.cpp"
Cohesion: 0.33
Nodes (7): genLog(), outputPinUsable(), main(), testCutAt127(), testFormatsLikeSnprintf(), testNullSink(), testOneWritePerCall()

### Community 119 - "FakeLog"
Cohesion: 0.25
Nodes (4): FakeLog, writes, SerialStandIn, captured

### Community 120 - "harness.cpp"
Cohesion: 0.19
Nodes (29): boot(), checkpoint(), closePage(), drag(), expectCmd(), expectNoCmd(), expectText(), expectTrue() (+21 more)

### Community 121 - "CallResult"
Cohesion: 0.17
Nodes (10): CallResult, status, text, CallStatus, NoMemory, NotFound, Ok, Undelivered (+2 more)

### Community 122 - "PatternInfo"
Cohesion: 0.25
Nodes (7): PatternInfo, degrees, key, label, slot_count, table, hostLegacyPattern()

### Community 123 - "EngErr"
Cohesion: 0.04
Nodes (29): EngErr, BadRpm, BadSlotCount, BufferOverflow, GpioFail, NoTable, NotInitialized, Ok (+21 more)

### Community 124 - "ConnPhase"
Cohesion: 0.29
Nodes (7): ConnPhase, CONNECTED, CONNECTING, DISCONNECTED, DISCOVERING, ERROR, PROVISIONING

### Community 125 - "LogId"
Cohesion: 0.10
Nodes (20): LogId, ApplyFailed, BootStartFailed, IsrCost, IsrCostNeedsRunning, IsrCostNoAlarm, IsrCostStalled, NamedApplyFailed (+12 more)

### Community 127 - "PatternDesc"
Cohesion: 0.13
Nodes (19): PatternDesc, builtin_index, channel_mask, handle, key, table, SavedShape, active (+11 more)

### Community 128 - "ExecBind.cpp"
Cohesion: 0.19
Nodes (16): clockOps(), E(), eApply(), eCycleStart(), eEdge(), eFreeze(), eHealth(), eInvert() (+8 more)

### Community 129 - "ValidationResult"
Cohesion: 0.40
Nodes (5): ValidationResult, message, ok, rule, src_offset

### Community 130 - "test_app_executor.cpp"
Cohesion: 0.20
Nodes (11): execInit(), eq(), L(), Lg(), main(), makePorts(), Rig, f (+3 more)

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
Cohesion: 0.08
Nodes (16): Live, cycle_us, edge, rpm_now, commands(), describe(), readLive(), readState() (+8 more)

### Community 140 - "TelHooks.cpp"
Cohesion: 0.24
Nodes (13): live(), state(), tActiveDegrees(), tActivePatternKey(), tBaseRpm(), tChannelMask(), tCurrentRpm(), tCycleDurationUs() (+5 more)

### Community 141 - "ui_internal.h"
Cohesion: 0.19
Nodes (7): ui_base_register(), InvertFn, PatternFn, RpmFn, RunFn, registerUiModules(), registerUiModules()

### Community 142 - "board_host_sim.cpp"
Cohesion: 0.06
Nodes (8): flush_cb(), flushedAreas(), pointer_read(), Area, x1, x2, y1, y2

### Community 143 - "LogArgs"
Cohesion: 0.14
Nodes (17): LogArgs, flag, health, i0, i1, q0, q1, text (+9 more)

### Community 144 - "PatternDir"
Cohesion: 0.17
Nodes (11): PatternDir, candidate, cap_idx, cap_keys, clock, hooks, previous, scratch (+3 more)

### Community 145 - "HomeScreen.kt"
Cohesion: 0.09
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
Cohesion: 0.10
Nodes (20): TableInfo, channel_mask, degrees, seq, slot_count, valid, readActiveTable(), World (+12 more)

### Community 152 - "run_fixtures.mjs"
Cohesion: 0.12
Nodes (27): abi, call(), counts, crcTable, cstr(), decl, editFx, eq() (+19 more)

### Community 153 - "test_wasm_surface.cpp"
Cohesion: 0.25
Nodes (25): sg_new(), sg_out_len(), sg_revision(), argsOf(), callByName(), hex8(), io(), isSigned() (+17 more)

### Community 154 - "audit.cpp"
Cohesion: 0.21
Nodes (21): audit(), auditTreeJson(), clean(), clsName(), collectTargets(), coordsOf(), findRoot(), findTabview() (+13 more)

### Community 155 - "RefSerial"
Cohesion: 0.15
Nodes (6): finishChild(), runForked(), trace(), RefSerial, alarm, body()

### Community 156 - "makeScenario"
Cohesion: 0.33
Nodes (4): begin(), makeScenario(), Rng, s

### Community 157 - "testViewsRows"
Cohesion: 0.14
Nodes (24): 1. `core/sig_edit/Ops.h`, 3. `core/sig_edit/View.h` and `Tool.h`, 6. Reference and fixtures, Editor core contract v1, What the rows cover, domainDegrees(), hitEdge(), milliDegFromUnits() (+16 more)

### Community 158 - "fixtures.mjs"
Cohesion: 0.13
Nodes (16): pageOps, sessions, fromHex(), goldenDir, here, opsFixture, profileFixture, root (+8 more)

### Community 159 - "ui_keypad.cpp"
Cohesion: 0.11
Nodes (21): KeypadReq, caption, ctx, decimals, initial, max, min, unit (+13 more)

### Community 160 - "Root"
Cohesion: 0.11
Nodes (19): markSeen(), Rect, x1, x2, y1, y2, rh(), Root (+11 more)

### Community 161 - "FakeClock"
Cohesion: 0.33
Nodes (3): FakeClock, ms, us

### Community 162 - "reference_edit.py"
Cohesion: 0.14
Nodes (16): _candidate(), clone(), compact(), domain_edges(), edges_of_level(), fine_mask(), _j(), level_without_phase() (+8 more)

### Community 163 - "builtin_tables fixture"
Cohesion: 0.40
Nodes (4): builtin_tables fixture, Check and regenerate, Format, Rule

### Community 165 - "test_dsl_validator.cpp"
Cohesion: 0.21
Nodes (20): failingRule(), main(), run_all(), test_ok_60_2_cam(), test_rule_10_empty_ast(), test_rule_11_source_too_long(), test_rule_12_duplicate_wheel(), test_rule_1_duplicate_pin() (+12 more)

### Community 166 - "main.js"
Cohesion: 0.15
Nodes (21): currentTool(), drawLane(), drawPreview(), laneLevels(), lanePoints(), laneTemplate, panels, previewEl (+13 more)

### Community 167 - "selfcheck"
Cohesion: 0.16
Nodes (15): all_golden(), _channel_json(), check_fixtures(), conversion_cases(), _cyclic_close(), expected_files(), gold(), _jstr() (+7 more)

### Community 169 - "_fail"
Cohesion: 0.15
Nodes (15): _bool(), _digits(), _fail(), _hex4(), _index(), _name_of(), parse_json(), _parse_number() (+7 more)

### Community 170 - "test_ui_stepper.cpp"
Cohesion: 0.16
Nodes (17): stepApply(), stepBegin(), Stepper, max, min, repeats, value, stepSize() (+9 more)

### Community 172 - "Metrics"
Cohesion: 0.11
Nodes (18): isqrt64(), Metrics, design_px_per_mm_x100, edge, font_body, font_label, font_value, gap (+10 more)

### Community 173 - "test_sig_json.cpp"
Cohesion: 0.27
Nodes (14): allZero(), bytesStr(), emit(), genProfile(), genText(), main(), parseExact(), rnd() (+6 more)

### Community 174 - "string"
Cohesion: 0.24
Nodes (14): addFaults(), eol(), frameToken(), jsonString(), jsonValue(), knownWord(), makeBuilt(), makeJson() (+6 more)

### Community 175 - "record"
Cohesion: 0.19
Nodes (14): rectOf(), Assertion, id, msg, ok, drawsSomething(), endScenario(), expectFlushedWithin() (+6 more)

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
Cohesion: 0.22
Nodes (11): boundary(), compileProfile(), genTeeth(), genWindows(), siftDown(), Sink, cap, n (+3 more)

### Community 180 - "Row"
Cohesion: 0.21
Nodes (10): hexDecode(), hexVal(), loadRows(), Row, json, name, record, section (+2 more)

### Community 181 - "@playwright/test"
Cohesion: 0.15
Nodes (12): @playwright/test, description, devDependencies, @playwright/test@1.66.0, name, private, scripts, start (+4 more)

### Community 182 - "json_rows"
Cohesion: 0.19
Nodes (8): json_rows(), acc(), rej(), json_status(), O, surface_rows(), p(), r()

### Community 183 - "view"
Cohesion: 0.27
Nodes (11): deg_text(), domain_degrees(), hit_edge(), mdeg_from_units(), op_rows(), same(), session_drag(), snap_units() (+3 more)

### Community 184 - "helpers.mjs"
Cohesion: 0.47
Nodes (10): act(), clickOne(), driveControls(), driveOp(), opCalls(), pair(), pair2(), setCheck() (+2 more)

### Community 185 - "base_profiles"
Cohesion: 0.20
Nodes (6): base_profiles(), default_profile(), drag_rows(), extra_golden(), session_rows(), _sym60()

### Community 186 - "Paint"
Cohesion: 0.25
Nodes (7): Paint, a, b, e, init, level, n

### Community 187 - "Session"
Cohesion: 0.22
Nodes (9): Session, cap, count, first, hist, pos, revision, scratch (+1 more)

### Community 188 - "LittleFSInit.cpp"
Cohesion: 0.36
Nodes (6): ILog, initLittleFS(), littleFsSetLog(), littleFsSmokeTest(), logf(), logText()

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

### Community 195 - "Validator.cpp"
Cohesion: 0.48
Nodes (4): expandedSlotCount(), mk(), sameWheel(), validate()

### Community 196 - "view.js"
Cohesion: 0.43
Nodes (6): doOp(), wirePanel(), mdegOfTyped(), PLOT_W, typedNumber(), wholeOfTyped()

### Community 197 - "refresh"
Cohesion: 0.48
Nodes (7): hex8(), openFile(), redo(), refresh(), saveFile(), start(), undo()

### Community 198 - "test_dsl_profile_parity.cpp"
Cohesion: 0.47
Nodes (3): checkSource(), main(), toProfile()

### Community 200 - "Load"
Cohesion: 0.40
Nodes (5): Load, Applied, CompileFailed, NotAdopted, Refused

### Community 201 - "core.js"
Cohesion: 0.40
Nodes (4): FIELD, loadModule(), OP, REQUIRED

### Community 202 - "edit_ops fixture"
Cohesion: 0.50
Nodes (3): edit_ops fixture, Emit and check, Rule

### Community 203 - "profile_json fixture"
Cohesion: 0.50
Nodes (3): Emit and check, profile_json fixture, Rule

### Community 204 - "run_sim.sh"
Cohesion: 0.83
Nodes (3): notrun(), run_sim.sh script, val()

### Community 205 - "loop_b.sh"
Cohesion: 0.83
Nodes (3): finish(), last_line(), loop_b.sh script

## Knowledge Gaps
- **1082 isolated node(s):** `IDLE`, `REQUESTING`, `BOUND`, `UNAVAILABLE`, `LOST` (+1077 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 1882 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **25 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `Format` connect `siggen_core.cpp` to `reference_edit.py`, `base_profiles`, `ProfileJson.cpp`, `Profile`, `profile_json fixture`, `validateProfile`, `test_wasm_surface.cpp`, `compile_expectations`, `testViewsRows`?**
  _High betweenness centrality (0.034) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Profile` (e.g. with `6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)` and `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)`) actually correct?**
  _`Profile` has 2 INFERRED edges - model-reasoned connections that need verification._
- **What connects `IDLE`, `REQUESTING`, `BOUND` to the rest of the system?**
  _1082 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `test_dsl_lexer.cpp` be split into smaller, more focused modules?**
  _Cohesion score 0.056338028169014086 - nodes in this community are weakly interconnected._
- **Why does `NdjsonProtocol` connect `.encode` to `AdvancedScreen.kt`, `NdjsonProtocolTest`, `ConnectionViewModel`, `DeviceRepository.kt`, `TcpClient.kt`, `CustomBuilderScreen.kt`?**
  _High betweenness centrality (0.031) - this node is a cross-community bridge._
- **Are the 7 inferred relationships involving `TableCkpGenerator` (e.g. with `.cycleDurationUs()` and `.cycleStartUs()`) actually correct?**
  _`TableCkpGenerator` has 7 INFERRED edges - model-reasoned connections that need verification._
- **Should `Android DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.06458635703918723 - nodes in this community are weakly interconnected._