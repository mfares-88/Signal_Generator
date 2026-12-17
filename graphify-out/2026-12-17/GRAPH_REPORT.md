# Graph Report - 00.Signal_Generator  (2026-12-16)

## Corpus Check
- 242 files · ~221,254 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 57 file(s) not represented in the graph (top: .log 20, .xml 17, (none) 8)

## Summary
- 3666 nodes · 7984 edges · 172 communities (148 shown, 24 thin omitted)
- Extraction: 90% EXTRACTED · 10% INFERRED · 0% AMBIGUOUS · INFERRED: 764 edges (avg confidence: 0.86)
- Token cost: 0 input · 0 output

## Graph Freshness
- Built from commit: `010f615a`
- Run `git rev-parse HEAD` and compare to check if the graph is stale.
- Run `graphify update .` after code changes (no API cost).

## Community Hubs (Navigation)
- C++ DSL Compiler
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
- test_dsl_validator.cpp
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
- CaptureRecorder.cpp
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
- SlotPeriod.h
- ui_widgets.cpp
- run_pipeline.sh
- stdint
- TableCkpGenerator
- Profile
- test_sig_compile.cpp
- test_nvs_schema.cpp
- test_sig_model.cpp
- Scenario
- CustomBuilderScreen.kt
- screen_home.cpp
- Status
- requirements
- test_period_handoff.cpp
- test_dsl_lexer.cpp
- .mcp.json
- pio_trust_proxy.sh
- README.md
- Dispatch.cpp
- sig_golden_profiles.h
- compileProfile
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
- .apply
- ref_world.cpp
- ref_golden_check.cpp
- test_builtin_tables_golden.cpp
- tools/capture
- golden_profiles
- Fake
- base_level
- Row
- Digitiser
- main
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
- FakeEngine
- DeviceState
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
- Live
- pc.sh
- port.sh
- send.sh
- PulseEngineAdapter
- TelHooks.cpp
- ui_internal.h
- EngErr
- LogArgs
- PatternDir
- WorldEngine
- fault
- test_exec_log.cpp
- test_app_executor_diff.cpp
- Eng
- Updates
- TableInfo
- ExecLog.cpp
- test_slot_period.cpp
- screen_sweep.cpp
- RefSerial
- makeScenario
- EngineTable
- HealthEvent
- parse
- runForked
- FakeClock
- HzVec
- builtin_tables fixture
- Clock
- Vec
- Cand
- KpField
- IClock
- engApply
- shim/EdgePulseCapture.h

## God Nodes (most connected - your core abstractions)
1. `TableCkpGenerator` - 89 edges
2. `Profile` - 58 edges
3. `Fake` - 52 edges
4. `Status` - 52 edges
5. `Host` - 43 edges
6. `tr()` - 41 edges
7. `PatternRef` - 41 edges
8. `NdjsonProtocol` - 40 edges
9. `Fake` - 39 edges
10. `BuilderState` - 39 edges

## Surprising Connections (you probably didn't know these)
- `4.1 `lib/ckp_gen/` — The Signal Generator Engine` --references--> `TableCkpGenerator`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/ckp_gen/TableCkpGenerator.h
- `Format` --references--> `crc32()`  [INFERRED]
  contracts/fixtures/builtin_tables/README.md → test/test_builtin_tables_golden.cpp
- `🏗️ ESP32-S3 Signal Generator — Architecture Overview` --references--> `AppState`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → core/app_core/AppState.h
- `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)` --references--> `Channel`  [INFERRED]
  contracts/signal_model/README.md → core/sig_model/Profile.h
- `4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection)` --references--> `WifiLinkTelemetry`  [INFERRED]
  _0.Overview-Diagram/architecture_overview.md → lib/wifi_link/wifi_link.h

## Import Cycles
- None detected.

## Communities (172 total, 24 thin omitted)

### Community 0 - "C++ DSL Compiler"
Cohesion: 0.09
Nodes (23): isAsciiDigit(), isAsciiWhitespace(), isRunSuffix(), isTypeLetter(), Lexer, eof_seen_, err_msg_, error_ (+15 more)

### Community 1 - "Android DSL Compiler"
Cohesion: 0.07
Nodes (30): SettingsStore, Keys, acceptClient(), beginStaJoin(), buildAndSendTelemetry(), deriveApIdentity(), emitLinkFrame(), handleForget() (+22 more)

### Community 2 - "Control Queue Messages"
Cohesion: 0.04
Nodes (31): TableCkpGenerator, _bundle, _bundle_mask, _bundle_width, _cycle_duration_us, _cycle_start_us, _edge_counter, _home_core (+23 more)

### Community 3 - "display_jc4827w543.cpp"
Cohesion: 0.08
Nodes (11): my_disp_flush(), my_print(), my_touchpad_read(), pick_display_rotation(), pixelAlloc(), uiRuntimeStart(), heap_caps_malloc(), PixelMem (+3 more)

### Community 4 - "DiscoveryManager"
Cohesion: 0.13
Nodes (3): DiscoveryManager, DiscoveryListener, DiscoveredDevice

### Community 5 - "exec_ports_esp.cpp"
Cohesion: 0.05
Nodes (14): onEdge(), ARDUINO_ISR_ATTR EdgePulseCapture::onEdgeISR(), fastGpioRead(), ArduinoClock, SignalPins, cam1_out, cam2_out, capture_in (+6 more)

### Community 6 - "AdvancedScreen.kt"
Cohesion: 0.07
Nodes (5): PatternEntry, ChannelLeds(), HomeScreen(), PatternSelector(), RpmDial()

### Community 7 - "RPM Keypad UI"
Cohesion: 0.13
Nodes (11): build.sh script, Build headless / CI, SignalGen Companion — Android App, Install on device, On-device verification deferred — requires physical phone + board, Prerequisites, Run unit tests, SignalGen Companion — Android App (+3 more)

### Community 8 - "AppState"
Cohesion: 0.14
Nodes (28): AppNotes, dsl_error, generation, loopback_error, copyCut(), notesInit(), notesSetDslError(), notesSetLoopbackError() (+20 more)

### Community 9 - ".encode"
Cohesion: 0.20
Nodes (27): NdjsonProtocol, Ack, CapStartFrame, CapStopFrame, CatBegin, CatEnd, CompFrame, ForgetWifiFrame (+19 more)

### Community 10 - "test_ui_registry.cpp"
Cohesion: 0.09
Nodes (40): UiClass, Compact, Expanded, Headless, uiClassFor(), offered(), offeredAt(), offeredCount() (+32 more)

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
Cohesion: 0.09
Nodes (3): ScanResultEntry, DeviceRepository, ConnectionViewModel

### Community 15 - "world16.cpp"
Cohesion: 0.08
Nodes (26): engFreeze(), engSetInvert(), loopHasError(), loopMsg(), loopTick(), nextStep(), nvsSaveAll(), nvsSetRpmDebounced() (+18 more)

### Community 16 - "test_dsl_validator.cpp"
Cohesion: 0.06
Nodes (51): DslAngularEntry, degrees, DslRunEntry, suffix, value, ProgramAst, wheels, Rotation (+43 more)

### Community 17 - "NVS Storage"
Cohesion: 0.15
Nodes (12): CaptureReport, high_us, period_us, timestamp_us, EdgePulseCapture, ARDUINO_ISR_ATTR, _lastLevel, _lastRise (+4 more)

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
Nodes (40): Fake, adopt_null, apply_err, apply_fail_count, builtin, busy, busy_i, cap_start_ok (+32 more)

### Community 23 - "🏗️ ESP32-S3 Signal Generator — Architecture Overview"
Cohesion: 0.09
Nodes (25): 10. Key Concepts Glossary, 1. The Big Picture — What Does This Project Do?, 2. Top-Level System Diagram, 3. The Command Queue — The Heart of the System, 4.1 `lib/ckp_gen/` — The Signal Generator Engine, 4.2 `lib/patterns/` — The Pattern Library, 4.3 `lib/dsl/` — The Custom Pattern Language, 4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15) (+17 more)

### Community 24 - "test_measure_period.py"
Cohesion: 0.10
Nodes (19): check_includes_resolve(), check_sections(), _const_ok(), first_line(), line_of(), main(), p10(), p11() (+11 more)

### Community 25 - "reference_model.py"
Cohesion: 0.14
Nodes (9): add_vr_lines(), check_events(), events_from_levels(), expand(), mask_splits_vr_pair(), shift_levels(), shift_lines(), shift_result() (+1 more)

### Community 26 - "app_bus.cpp"
Cohesion: 0.08
Nodes (17): app_bus::call(), app_bus_owner::complete(), app_bus_owner::receive(), app_bus_owner::setActiveTable(), app_bus::readSaved(), app_bus::readState(), app_bus::submit(), copyStateFn() (+9 more)

### Community 27 - "exec16_ports.h"
Cohesion: 0.06
Nodes (8): capStart(), clock(), engine(), makePorts(), runExecStream(), sink(), WorldClock, WorldLog

### Community 28 - "ref16_shims.cpp"
Cohesion: 0.06
Nodes (4): diagStackFree(), sweepInit(), textFree(), uxTaskGetStackHighWaterMark()

### Community 29 - "GenError"
Cohesion: 0.07
Nodes (16): GenError, BAD_RPM, BAD_SLOT_COUNT, BUFFER_OVERFLOW, GPIO_FAIL, NO_TABLE, NOT_INITIALIZED, OK (+8 more)

### Community 30 - "InteractiveWaveform.kt"
Cohesion: 0.06
Nodes (11): detectDragNearestCursor(), drawCursor(), drawGridAndGaps(), drawLanes(), InteractiveWaveform(), MeasurementPanel(), MeasureRow(), slotToX() (+3 more)

### Community 31 - "Exec"
Cohesion: 0.07
Nodes (33): appendBounded(), Exec, active, cfg_rpm, fault_stop, has_active, health, inverted (+25 more)

### Community 32 - "AppHost.cpp"
Cohesion: 0.12
Nodes (8): appHostJson(), hostReadState(), hostSubmit(), JsonSink, makeHost(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow()

### Community 33 - "Android Build Outcome"
Cohesion: 0.10
Nodes (3): MainActivity, SignalGenTheme(), WaveformColors

### Community 34 - "CaptureRecorder.cpp"
Cohesion: 0.11
Nodes (17): 4.7 `lib/ckp_capture/` — Signal Capture (Input Recording), captureFetchPattern(), captureLoopbackErrorMsg(), captureLoopbackHasError(), captureLoopbackTick(), CaptureState, armed, done (+9 more)

### Community 35 - "AppNav.kt"
Cohesion: 0.06
Nodes (9): AdvancedScreen(), AppNav(), BottomBar(), ConnectionChip(), Dest, Advanced, Connection, Custom (+1 more)

### Community 36 - "Orchestration Skill"
Cohesion: 0.22
Nodes (9): pixelFree(), TableCkpGenerator::TableCkpGenerator(), canonicalizeBuffer(), dslCompileAst(), expandWheel(), gcd_u32(), heap_caps_free(), lcm_u32() (+1 more)

### Community 37 - "PatternRef"
Cohesion: 0.09
Nodes (26): PatternRef, channel_mask, degrees, name_key, rpm_scaler, slot_count, table, builtinByIndex() (+18 more)

### Community 38 - "ExecPorts"
Cohesion: 0.06
Nodes (34): CaptureOps, ctx, ClockOps, ctx, DiagOps, ctx, DslOps, ctx (+26 more)

### Community 39 - "main.cpp"
Cohesion: 0.08
Nodes (39): appHostSerial(), ILog, initLittleFS(), littleFsSetLog(), littleFsSmokeTest(), logf(), logText(), serialCliPoll() (+31 more)

### Community 40 - "screen_wave.cpp"
Cohesion: 0.19
Nodes (19): close_wave_panel(), on_wave_back(), on_wave_drag(), on_wave_live_tick(), on_wave_pause(), on_wave_tick(), on_wave_zoom_in(), on_wave_zoom_out() (+11 more)

### Community 41 - "Run"
Cohesion: 0.20
Nodes (3): engErrText(), applyFailText(), Run

### Community 42 - "Pattern Storage"
Cohesion: 0.29
Nodes (9): dependencies, opencode-antigravity-auth@^1.3.0, opencode-gemini-auth@^1.3.7, repomix@^1.15.0, sub-agents-mcp@^0.5.1, opencode-antigravity-auth, opencode-gemini-auth, repomix (+1 more)

### Community 43 - "test_sig_table_events.cpp"
Cohesion: 0.06
Nodes (75): 6.1 `core/sig_model/Status.h`, 6.2 Angle, event, normal form (`Angle.h`, `EdgeEvent.h`), 6.3 Event-list functions (`core/sig_compile/Events.h`), 6.5 Level functions — what each mode means, 6.6 Profile compiler (`core/sig_compile/Compile.h`), 6.7 VR derivation (`addVrLines`), Signal model contract v1, addVrLines() (+67 more)

### Community 44 - "SavedList"
Cohesion: 0.18
Nodes (26): savedAdd(), savedBegin(), SavedEntry, channel_mask, degrees, key, reserved, slot_count (+18 more)

### Community 45 - "Android Home Screen"
Cohesion: 0.31
Nodes (6): main(), test_friendly_name_lookup(), test_legacy_index_out_of_range(), test_legacy_index_sixty_minus_two(), test_legacy_index_zero(), test_with_cam_channel_masks()

### Community 46 - "Connection Screen"
Cohesion: 0.20
Nodes (10): GapPosition, GAP_AT_END, GAP_AT_START, SignalConfig, gapLvl, gapPos, nMiss, nTeeth (+2 more)

### Community 47 - "test_sig_vr.cpp"
Cohesion: 0.08
Nodes (47): CompileOptions, vr_cam, vr_ckp, VrPair, Ckp, Cmp, VrSpec, pair (+39 more)

### Community 48 - "TableCkpGenerator.cpp"
Cohesion: 0.07
Nodes (12): TableCkpGenerator::armTimer(), TableCkpGenerator::failStop(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::getReverse(), TableCkpGenerator::leave() (+4 more)

### Community 49 - "SlotPeriod.h"
Cohesion: 0.29
Nodes (11): AlarmPlan, alarm_count, reload_count, valid, maxTicks(), minPeriodTicks(), minTicks(), periodAllowed() (+3 more)

### Community 50 - "ui_widgets.cpp"
Cohesion: 0.15
Nodes (24): lv_obj_t, on_sweep_live_tick(), open_sweep_panel(), sweep_open(), open_wave_panel(), wave_open(), close_numeric_keypad(), kb_hide() (+16 more)

### Community 51 - "run_pipeline.sh"
Cohesion: 0.26
Nodes (17): board_build(), c_stop(), emit_line(), first_line_fixed(), first_line_re(), hash_stream(), last_nonempty(), pio_fail_msg() (+9 more)

### Community 52 - "stdint"
Cohesion: 0.08
Nodes (6): SerialLog, PatternFriendlyName, friendly, key, IClock, ILog

### Community 53 - "TableCkpGenerator"
Cohesion: 0.09
Nodes (8): TableCkpGenerator, TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::getCycleDurationUs(), TableCkpGenerator::getCycleStartUs(), TableCkpGenerator::getEdgeCounter(), TableCkpGenerator::getInverted(), TableCkpGenerator::isRunning(), TableCkpGenerator::setInverted()

### Community 54 - "Profile"
Cohesion: 0.17
Nodes (25): 6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`), Profile record contract v1, 6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`), crc32(), blockSize(), decodeProfile(), encodedSize(), encodeProfile() (+17 more)

### Community 55 - "test_sig_compile.cpp"
Cohesion: 0.15
Nodes (38): makeRun(), base(), buildGolden(), miss(), sym(), at(), Bytes, comp() (+30 more)

### Community 56 - "test_nvs_schema.cpp"
Cohesion: 0.08
Nodes (38): Action, Current, Migrate, Newer, Stamp, Untouched, decide(), settle() (+30 more)

### Community 57 - "test_sig_model.cpp"
Cohesion: 0.18
Nodes (27): baseProfile(), eqBoth(), goldenH(), main(), missCh(), setBytes(), symCh(), testAngleProperties() (+19 more)

### Community 58 - "Scenario"
Cohesion: 0.07
Nodes (33): runJson(), runSerial(), refSerialLegacyIdx(), refSerialReset(), begin(), finish(), runJson(), runSerial() (+25 more)

### Community 59 - "CustomBuilderScreen.kt"
Cohesion: 0.13
Nodes (16): AddRowButton(), ApplyStep(), buildLanes(), ChannelsStep(), CharCounterRow(), CustomBuilderScreen(), labelFor(), NavBar() (+8 more)

### Community 61 - "screen_home.cpp"
Cohesion: 0.17
Nodes (23): apply_channel_leds(), build_home_tab(), category_for_pattern(), ci_lower(), ci_substr(), current_pattern_row(), fuzzy_score(), fuzzy_score_one() (+15 more)

### Community 62 - "Status"
Cohesion: 0.06
Nodes (34): Status, BadArgument, BadDuty, BadEdges, BadEvents, BadKey, BadMode, BadRuns (+26 more)

### Community 67 - "test_period_handoff.cpp"
Cohesion: 0.12
Nodes (28): HwTimer, alarm_en, auto_reload, count, fires_when_past, isr_at, isr_delay, load (+20 more)

### Community 68 - "test_dsl_lexer.cpp"
Cohesion: 0.21
Nodes (18): main(), run_all(), test_canonical_example(), test_empty_source_is_eof(), test_error_fraction_followed_by_letter(), test_error_fraction_missing_denominator(), test_error_int_overflow(), test_error_stray_suffix() (+10 more)

### Community 73 - "Dispatch.cpp"
Cohesion: 0.27
Nodes (28): callCmd(), dispatchText(), dupText(), emitCat(), emitErr(), emitOk(), emitPatternList(), emitStr() (+20 more)

### Community 74 - "sig_golden_profiles.h"
Cohesion: 0.09
Nodes (44): statusName(), allZero(), FixtureRecord, bytes, length, name, status, goldenName() (+36 more)

### Community 75 - "compileProfile"
Cohesion: 0.10
Nodes (35): boundary(), CompileInfo, count, cycle_deg, compileProfile(), compileWorkBound(), genTeeth(), genWindows() (+27 more)

### Community 77 - "pico_capture.py"
Cohesion: 0.17
Nodes (13): build_parser(), chk(), cmd_block(), cmd_stream(), handle_chunk(), on_ready(), Fatal, load_sdk() (+5 more)

### Community 78 - "Channel"
Cohesion: 0.08
Nodes (28): get16(), parseChannels(), Channel, duty_den, duty_num, enabled, initial_high, invert (+20 more)

### Community 79 - "Sweep.cpp"
Cohesion: 0.11
Nodes (27): cfgLock(), cfgUnlock(), IGenerator, nowUs(), SweepConfig, high_rpm, interval_us, low_rpm (+19 more)

### Community 80 - "CompileRow"
Cohesion: 0.22
Nodes (9): CompileRow, bound, cycle, hallCount, hallCrc, name, vrBound, vrCam (+1 more)

### Community 81 - "edge_checks.py"
Cohesion: 0.19
Nodes (10): add_soak_options(), build_parser(), _fmt_t(), InputError, levels_check(), main(), read_edges(), _read_npy() (+2 more)

### Community 82 - "test_app_dispatch_diff.cpp"
Cohesion: 0.16
Nodes (24): addFaults(), compare(), Counter, mismatches, run, eol(), hexOf(), inputOf() (+16 more)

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

### Community 92 - ".apply"
Cohesion: 0.23
Nodes (3): TableCkpGenerator::debugFreezeTimer(), TableCkpGenerator::startR(), TableCkpGenerator::stopR()

### Community 93 - "ref_world.cpp"
Cohesion: 0.11
Nodes (10): availableNow(), countedFree(), ref_free(), ref_sscanf(), ref_strtol(), RefSerial::available(), RefSerial::peek(), RefSerial::read() (+2 more)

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
Cohesion: 0.11
Nodes (23): ack(), diff(), keyOf(), label(), Row, calls, check_calls, check_store (+15 more)

### Community 102 - "main"
Cohesion: 0.20
Nodes (18): D(), dirAdopt(), dirCaptureStopAndRegister(), dirCompile(), dirDiscard(), dirDropPrevious(), fillSaved(), fillSavedThunk() (+10 more)

### Community 103 - "check_ports_purity.py"
Cohesion: 0.18
Nodes (9): compile_header(), data_definitions(), main(), run_scan(), run_selftest(), expect_clean(), expect_rule(), mk() (+1 more)

### Community 104 - "test_app_dispatch.cpp"
Cohesion: 0.16
Nodes (17): faults(), main(), makeSeg(), report(), Rng, s, rpick(), Seg (+9 more)

### Community 105 - "CmdPayload"
Cohesion: 0.12
Nodes (16): CmdPayload, key, name, read, save, sweep, text, val (+8 more)

### Community 106 - "SerialSession"
Cohesion: 0.15
Nodes (20): equalsNoCase(), isKnownTextWord(), legacyOpcode(), legacySelectWheel(), legacySweep(), resetLine(), serialBegin(), SerialIo (+12 more)

### Community 107 - "test_app_text.cpp"
Cohesion: 0.15
Nodes (20): isDigit(), isSpace(), parseLong32(), scanU32(), scanWord(), L32Vec, in, ok (+12 more)

### Community 108 - "CmdType"
Cohesion: 0.11
Nodes (19): CmdType, CaptureStart, CaptureStop, DebugIsrCost, DebugStall, DeleteUser, LoadDsl, ReadUserDsl (+11 more)

### Community 109 - "frozen/serial_cli.cpp"
Cohesion: 0.09
Nodes (16): ioNowMs(), ioSleepMs(), serialCliBegin(), dispatch_text(), emit_pattern_list(), enq(), enqName(), enqSweep() (+8 more)

### Community 110 - "board.h"
Cohesion: 0.18
Nodes (8): caps(), BoardCaps, capture_inputs, display_diag_mm, display_height, display_width, name, signal_outputs

### Community 111 - "test_app_json.cpp"
Cohesion: 0.21
Nodes (20): ack(), dispatchJson(), jsonLoadDsl(), jsonSave(), jsonSelNamed(), jsonSweep(), decodeStr(), jsonFindKey() (+12 more)

### Community 112 - "frozen/cmd_dispatch.cpp"
Cohesion: 0.19
Nodes (12): ack(), cmd_dispatch(), cmd_emit_catalog(), emitPatRow(), enqName(), enqVal(), findKey(), getId() (+4 more)

### Community 113 - "World"
Cohesion: 0.13
Nodes (14): World, alloc_attempts, enq_attempts, hi, in, json_out, next, now (+6 more)

### Community 115 - "randomProfile"
Cohesion: 0.18
Nodes (14): RunType, High, Missing, Teeth, appendUtf8(), randomProfile(), randomText(), Xorshift32 (+6 more)

### Community 116 - "Writer"
Cohesion: 0.31
Nodes (13): emitI32Line(), emitU32Line(), legacyPrintPattern(), wChar(), wI32(), wInit(), Writer, buf (+5 more)

### Community 117 - "PatternStorage.cpp"
Cohesion: 0.28
Nodes (9): buildPath(), deletePattern(), ensurePatternsDir(), listPatterns(), loadCompiledCache(), loadDsl(), saveCompiledCache(), saveDsl() (+1 more)

### Community 118 - "test_gen_log.cpp"
Cohesion: 0.19
Nodes (9): genLog(), outputPinUsable(), FakeLog, writes, main(), testCutAt127(), testFormatsLikeSnprintf(), testNullSink() (+1 more)

### Community 119 - "test_board_jc4827w543.cpp"
Cohesion: 0.13
Nodes (11): ILog, checkRefusal(), FakeLog, writes, main(), SerialStandIn, captured, testLogPortCompiles() (+3 more)

### Community 120 - "DslTokenType"
Cohesion: 0.20
Nodes (10): DslTokenType, TOK_COLON, TOK_COMMA, TOK_EOF, TOK_ERROR, TOK_FRACTION, TOK_INT, TOK_INT_SUFFIXED (+2 more)

### Community 121 - "CallResult"
Cohesion: 0.12
Nodes (13): CallResult, status, text, CallStatus, NoMemory, NotFound, Ok, Undelivered (+5 more)

### Community 122 - "PatternInfo"
Cohesion: 0.25
Nodes (7): PatternInfo, degrees, key, label, slot_count, table, hostLegacyPattern()

### Community 123 - "FakeEngine"
Cohesion: 0.10
Nodes (13): FakeEngine, a_deg, a_rpm, a_slots, a_table, freeze, h, inv (+5 more)

### Community 124 - "DeviceState"
Cohesion: 0.19
Nodes (15): DeviceState, ConnectionScreen(), DiscoveryCard(), ManualIpCard(), MonoRow(), ProvisioningCard(), StatusCard(), ConnectionUiState (+7 more)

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
Cohesion: 0.29
Nodes (6): ProgramAst, ValidationResult, message, ok, rule, src_offset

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
Cohesion: 0.12
Nodes (16): Health, age_ms, bound_ticks, count0, count1, edge, event, limit_ms (+8 more)

### Community 134 - "IPulseEngine"
Cohesion: 0.13
Nodes (4): engineOps(), liveFrom(), IPulseEngine, setLiveEngine()

### Community 135 - "Live"
Cohesion: 0.13
Nodes (12): Live, cycle_us, edge, rpm_now, telHooks(), wifiLinkInit(), WifiLinkTelemetry, app_bus::readLive() (+4 more)

### Community 140 - "TelHooks.cpp"
Cohesion: 0.24
Nodes (13): live(), state(), tActiveDegrees(), tActivePatternKey(), tBaseRpm(), tChannelMask(), tCurrentRpm(), tCycleDurationUs() (+5 more)

### Community 141 - "ui_internal.h"
Cohesion: 0.16
Nodes (8): build_advanced_tab(), make_adv_row(), ui_base_register(), InvertFn, PatternFn, RpmFn, RunFn, registerUiModules()

### Community 142 - "EngErr"
Cohesion: 0.14
Nodes (11): EngErr, BadRpm, BadSlotCount, BufferOverflow, GpioFail, NoTable, NotInitialized, Ok (+3 more)

### Community 143 - "LogArgs"
Cohesion: 0.15
Nodes (13): LogArgs, flag, health, i0, i1, q0, q1, text (+5 more)

### Community 144 - "PatternDir"
Cohesion: 0.17
Nodes (11): PatternDir, candidate, cap_idx, cap_keys, clock, hooks, previous, scratch (+3 more)

### Community 146 - "fault"
Cohesion: 0.17
Nodes (12): capFetch(), capStart(), engSetRpm(), engStart(), engStop(), fault(), nvsSetInvert(), nvsSetKey() (+4 more)

### Community 147 - "test_exec_log.cpp"
Cohesion: 0.27
Nodes (7): eq(), fmt(), H(), main(), s(), Sink, w

### Community 148 - "test_app_executor_diff.cpp"
Cohesion: 0.22
Nodes (7): managerTask(), ref16BootBlock(), ref16RunStream(), firstDiff(), frozenBody(), main(), parsePositive()

### Community 149 - "Eng"
Cohesion: 0.18
Nodes (11): Eng, degrees, frozen, hash, invert, rejects, rpm, running (+3 more)

### Community 150 - "Updates"
Cohesion: 0.20
Nodes (10): Updates, builtin_index, channel_mask, error, has, invert_mask, inverted, link (+2 more)

### Community 151 - "TableInfo"
Cohesion: 0.22
Nodes (9): TableInfo, channel_mask, degrees, seq, slot_count, valid, app_bus::readActiveTable(), ownSetActiveTable() (+1 more)

### Community 152 - "ExecLog.cpp"
Cohesion: 0.31
Nodes (7): LogOps, ctx, execLogFormat(), execLogLine(), execLogOps(), intOrDash(), stored()

### Community 153 - "test_slot_period.cpp"
Cohesion: 0.47
Nodes (8): absDiff(), checkPoint(), legacyUs(), main(), testBuiltins(), testHeadline(), testProperties(), testVectors()

### Community 154 - "screen_sweep.cpp"
Cohesion: 0.43
Nodes (6): close_sweep_panel(), on_sweep_apply(), on_sweep_back(), on_sweep_stop(), ui_force_output_off(), ui_force_output_on()

### Community 156 - "makeScenario"
Cohesion: 0.33
Nodes (4): begin(), makeScenario(), Rng, s

### Community 157 - "EngineTable"
Cohesion: 0.33
Nodes (4): EngineTable, degrees, slot_count, slots

### Community 158 - "HealthEvent"
Cohesion: 0.33
Nodes (6): HealthEvent, Cleared, None, Persisting, Resumed, Stalled

### Community 159 - "parse"
Cohesion: 0.80
Nodes (4): expectedMsg(), fail(), parse(), parseWheel()

### Community 160 - "runForked"
Cohesion: 0.33
Nodes (5): finishChild(), runForked(), trace(), alarm, body()

### Community 161 - "FakeClock"
Cohesion: 0.33
Nodes (3): FakeClock, ms, us

### Community 162 - "HzVec"
Cohesion: 0.33
Nodes (6): HzVec, deg, hz, rpm, slots, ticks

### Community 163 - "builtin_tables fixture"
Cohesion: 0.40
Nodes (4): builtin_tables fixture, Check and regenerate, Format, Rule

### Community 165 - "Vec"
Cohesion: 0.40
Nodes (5): Vec, deg, rpm, slots, ticks

### Community 166 - "Cand"
Cohesion: 0.50
Nodes (4): Cand, idx, label, score

### Community 167 - "KpField"
Cohesion: 0.50
Nodes (4): KpField, max, min, name

### Community 169 - "engApply"
Cohesion: 0.50
Nodes (4): engApply(), fnv(), ownTable(), stepBoundary()

## Knowledge Gaps
- **852 isolated node(s):** `generation`, `base_rpm`, `sweep_interval_us`, `stall_count`, `drop_count` (+847 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 1458 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **24 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `NdjsonProtocol` connect `.encode` to `NdjsonProtocolTest`, `ConnectionViewModel`, `DeviceRepository.kt`, `TcpClient.kt`, `CustomBuilderScreen.kt`, `DeviceState`?**
  _High betweenness centrality (0.069) - this node is a cross-community bridge._
- **Are the 8 inferred relationships involving `TableCkpGenerator` (e.g. with `4.1 `lib/ckp_gen/` — The Signal Generator Engine` and `.cycleDurationUs()`) actually correct?**
  _`TableCkpGenerator` has 8 INFERRED edges - model-reasoned connections that need verification._
- **What connects `generation`, `base_rpm`, `sweep_interval_us` to the rest of the system?**
  _852 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `C++ DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.09247311827956989 - nodes in this community are weakly interconnected._
- **Why does `DeviceState` connect `DeviceState` to `AppNav.kt`, `AdvancedScreen.kt`, `.encode`, `ConnectionViewModel`, `DeviceRepository.kt`, `ProvisioningManager`?**
  _High betweenness centrality (0.051) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Profile` (e.g. with `6.8 Profile record v1 (`core/sig_codec/Record.h`, `Crc32.h`)` and `6.4 Profile model (`core/sig_model/Profile.h`, `Profile.cpp`)`) actually correct?**
  _`Profile` has 2 INFERRED edges - model-reasoned connections that need verification._
- **Should `Android DSL Compiler` be split into smaller, more focused modules?**
  _Cohesion score 0.06745098039215686 - nodes in this community are weakly interconnected._