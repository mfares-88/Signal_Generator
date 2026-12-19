# Cycle 21 architect progress note (2026-12-17)

State: research done; plan file `_1.Plans/21.P4-IDF-Port_plan.md` being written in one pass.

Facts gathered (commands in plan §18):
- IDF v6.0.2 at ~/esp/esp-idf-v6.0.2 (`git describe` = v6.0.2); riscv32-esp-elf GCC 15.2.0.
- Probe (syntax-only, P4 toolchain, IDF flags -Wall -Werror -Wextra gnu++26): 50 shared units of
  core/, lib/, src/ and 11 UI units compile unchanged with a compat header that has millis, micros,
  delay, Serial.write and LittleFS.{mountpoint,totalBytes,usedBytes}. Failing, as expected:
  CaptureRecorder, EdgePulseCapture (GPIO API), LittleFSInit, PatternStorage (File API),
  serial_cli (Serial read side), lv_pool_alloc (Serial.printf/flush).
  Probe script: scratchpad p4probe/probe.py (not kept in the repo).
- sim/lvgl already excludes serial_cli.cpp (CMakeLists.txt:20). Scout's open question is closed.
- LVGL src tree of .pio/libdeps and of the spike's managed_components/lvgl__lvgl: identical (diff -rq).
- Sim at 1280x800 without --smoke: 29 scenarios, 0 failed, 50 findings (all keyboard key target_min),
  41 stale waivers (the 480x272 baseline), pool 52 %. With --smoke: PASS.
- P4 GPTimer default clock PLL_F80M -> 40 MHz reachable; dedic_gpio supported on P4;
  esp_timer_get_time in IRAM (ESP_TIMER_IN_IRAM default y); GPTIMER_ISR_CACHE_SAFE exists.
- esp_lvgl_port 2.7.2: recursive mutex, lv_init in its own task, lv_display_set_rotation always
  sends LV_EVENT_RESOLUTION_CHANGED, so 90<->270 at run time is one call.
- joltwallet/littlefs newest 1.23.4 (idf >= 5.0) on the registry.

Decisions taken (see plan §4): IDF project in `idf/`; no S3-compiled file edited; compat header with a
closed list; twins for clock, log, serial CLI, LittleFS init, PatternStorage; LVGL configured by
include/lv_conf.h through a P4 wrapper; WiFi in a later slice; UI-selectable rotation in slice 2
(board-level rotation + NVS key now).

## Status at hand-back (2026-12-17)

- Plan written: `_1.Plans/21.P4-IDF-Port_plan.md`, rev 1, 609 lines, sections 1-18.
- Not done by the architect: the three refuter passes (gate G0), tag `c21-base`, any build of the new project.
- Next for the orchestrator: refuters on the plan (lenses in plan §10), reconcile, tag, then gates K1, B1, A1.
- Open with the user: plan §16 (Q1 blocks gate F only).
- Scratch left on disk: `~/.cache/sg-c21/` (simulator build and the three run outputs of V5); safe to delete.

## Rev 2 in progress (2026-12-17, after the three plan refutes)

Reports read: plan-refute-isr-timing.md (R-IT1..6), plan-refute-ownership-races.md (F1..F8),
plan-refute-board-independence.md (F1..F14). New facts checked in vendored source:
- gptimer with intr_priority 0 gets ESP_INTR_FLAG_LOWMED -> esp_intr_flags_to_level = 1 (gptimer.c:277-278,
  esp_intr_alloc.h:382-385, intr_alloc.c:682-684). Interrupts are allocated on the calling core.
- DSI bridge ISR allocated in esp_lcd_new_panel_dpi (esp_lcd_panel_dpi.c:277); DMA2D ISRs at
  esp_lcd_dpi_panel_enable_dma2d -> esp_async_fbcpy_install -> dma2d_acquire_pool (dma2d.c:442, 457).
  lvgl_port_add_disp_dsi registers callbacks only (esp_lvgl_port_disp.c:139-166), no interrupt.
- esp_intr_dump(FILE*) exists (intr_alloc.c:1016); source names in soc/esp32p4/interrupts.c.
- CONFIG_UART_ISR_IN_IRAM (esp_driver_uart/Kconfig:3) forces ESP_INTR_FLAG_IRAM (uart.c:1999-2002).
- Port err path confirmed (esp_lvgl_port_disp.c:448-470 frees ctx, returns disp; :143-155 uses it).
- ISRCOST line format: `[gen] ISRCOST period_ticks= n_run= n_stop= cost_ns= load_pct=` (ExecLog.cpp:122).
- CaptureRecorder does not use EdgePulseCapture; it needs 7 GPIO names. NDJSON `comp` frame is
  answered `unsupported` with no state change (Dispatch.cpp:649); serial line buffer 256 B.
- Arduino core: `unsigned long micros(); unsigned long millis(); void delay(uint32_t);` (esp32-hal.h:167-169).
- S3 LittleFS Kconfig values read from the Arduino libs sdkconfig (lines 4495-4513).
- IDF component name = directory basename (component.cmake:152-160).

Design changes in rev 2: display/touch/UART/GPIO-service interrupts created on core 0 through a
helper task; taskLVGL priority 1; timer priority deferred by ruling; start hold kept on the port's
error path; app_main has no EdgePulseCapture; SG_IDF_DIR for the PARTIAL test; P4 port by VID:PID
1a86:55d3; cycle-residual bench check (bench_cycle.py).

## Status at hand-back, rev 2 (2026-12-17)

- Plan rev 2 written; §19 is the reconciliation table (7 majors, 21 minors, each with its sections).
- Majors: R-IT1 (core split + ruling R21-1, no generator edit), R-IT2 (B-P4.6a ISRCOST pass/fail,
  B-P4.7 with bench_cycle.py), R-IT3 (long-baseline estimator with resolution), OR-F1 (UART ISR in
  IRAM, row B-P4.U), OR-F2 (heap check, hold kept), BI-F1 (no EdgePulseCapture on the P4), BI-F2 (SG_IDF_DIR).
- One minor accepted in part: BI-F9 (regex is a net; diff review named as the other half).
- Not done by the architect: tag c21-base, any build, refuter pass on rev 2.
- New user question: Q11 (timer priority waits for slice 2).

## Rev 3 (2026-12-17, user answers to plan §16)

- Gate U PASSED (Q1: U-P4.1-4.4 all PASS). Orchestrator may write `U-P4-spike-check.ok`.
- Pins written `GPIOn (header pin p)`; map in plan §6.3. Jumper GPIO28 (pin 26) <-> GPIO31 (pin 18),
  fitted on request for B-P4.L1 only. PicoScope ch3 = GPIO28, ch4 = GPIO29.
- DSL file store not ported (Q8, decision D20): PatternStorage.cpp compiled on its no-op path;
  SIGGEN_USE_LITTLEFS given to lib/link_fw/store_fw.cpp only; twin, native test, old gate B4 and
  cut C-DSLFS removed. Gates now B1..B5 (B4 capture, B5 bench image). LittleFS kept for the pack store.
- Stress rows use NVS commits only (invert frames; fallback sweep frames with mode off).
- Q11 (timer priority waits for slice 2) is still open for the orchestrator to ask.
- Plan §20 lists the rev 3 changes; §19 touched at OR-F1, BI-F1, BI-F12.

## Rev 4 (2026-12-17, round-2 review plan-refute-rev3.md)

- N1 (major): bench_cycle.py redesigned: seed period from short pairs (k_n < per/8), median, long-range
  count from the measured period, pair counts must sum to the total, measured slot p0 replaces per.
- N2: J defined on a difference of two wrap stamps; cum error <= 2J (quiet >= stress); three-way
  verdict PASS / FAIL / NOT-DECIDED; quiet range 60 s; half-slot limit unchanged.
- N3: port check uses the configured buffer size B. N4: S3 source set defined, nine not-compiled files.
- N5: loop D gates judged on a machine with ESP-IDF; cloud PARTIAL accepted by no gate; Q12 open.
- Jumper GPIO28 (pin 26) <-> GPIO31 (pin 18) is fitted and stays; every row valid with it; bench pin
  line reads the capture input (cap_lo/cap_hi).
- PicoScope ch3 = GPIO28 (pin 26), ch4 = GPIO29 (pin 22), GND pin 21/27; S3 on ch1/ch2; new gate CP1:
  pico_capture.py --channels (capture-analyst), since the tool is fixed to A,B today.
- Open user questions: Q11, Q12.

## Rulings after gate B1 (2026-12-17), plan §21

- R21-2: D.1 = `warnings=0 shared_warnings=4`; allowlist `idf/shared_warnings.allow` (file|flag|count, 3 lines);
  build FAILS on any difference in either direction; fix of the three sites scheduled for slice 2.
- R21-3: console = ESP_CONSOLE_UART_CUSTOM + CUSTOM_NUM_0 + 921600 ratified; pins are Kconfig defaults
  (GPIO37/38); bench image prints `[bench] reset reason=`.
- R21-4: LV_USE_QRCODE is 1 in include/lv_conf.h:810 and in the sim; D.10 stays diff=0.

## Rev 5 in progress (2026-12-19, fresh architect run)

Task: record Q11/Q12 answers, parity rulings F4/F5/F6 + store-size reconciliation, Dec 17 deviations,
gate V minors triage, gate V exit checklist. Inputs being read; plan edits not yet made.

### Rev 5 done (2026-12-19, narrow housekeeping run)

Files edited: `_1.Plans/21.P4-IDF-Port_plan.md` only (header Rev 5 line; §16 heading + Q11, Q12 ANSWERED 2026-12-19;
§6.3 step 6 points to R21-5; §19 OR-F2 row back-filled with 2 x B = 163,840 B; new §22 deviations, new §23 gate V
triage + not-checked items by lens + numbered checklist rows 1-46). No code, build or git writes.

Findings:
- MAJOR: the 9b4c028 fix diff (90e02cc..9b4c028, 8 code files) has had no refuter; the three V reports predate it.
  Gate V needs the three lenses re-run on it (§23.2).
- minor: board.h "timeout_ms 0: one attempt, no wait" still open (firmware-core, comment only; text proposed in §23.1).
- minor: G5 (66 vs 60 lines) is a cycle-20 gate; its 60-line limit is not found in plan 20 by grep (A-R5-1).
- minor: M13 fake-sysfs layout and A-R5-2 (no host pipelines serial input) unverified.
- Ruling R21-5: port check 2 x B acknowledged as the contract value.
Triage: 14 minors = 9 fixed, 2 fixed with accepted remainder, 2 open (one issue), 1 accepted (F26), 1 documented+accepted.

Commands run (read-only): sed -n on plan ranges 1-12, 509-524, 543-594, 633-655, 767-783, 929-993, 316-326, 136-152;
grep -n G5/OR-F2/M17/R21 in plan (G5: no hit); grep in main-tree HANDOFF/handoff-log (G5 source = scout-transcript-1.md
item 5, cycle 20, 12-16 14:23); sed -n 215-237 display file (kPortCheckBytes = 2 x kBufBytes, line 65);
git show --stat 9b4c028 (12 files, +437 -29); cat of the three V reports; git show 9b4c028 B-progress.md additions;
ls ~/esp -> esp-idf-v6.0.2 with export.sh; $IDF_PATH empty (expected; scripts source export.sh themselves).
CHECKS: none run (design task; checklist rows are for the build-runner).

## §24 gate V bench-script rulings (2026-12-19, narrow run, HEAD 0a7ec32)

Task: rule on diff-refute-V2-bench.md F1 (100 RPM seed), F2 (k >= k_s coin flip), M14 surviving
mutations, F3-F5. Inputs read: refuter report; plan §6.8, §7.2, §8.5 B-P4.6b/B-P4.7, §9 M14;
idf/tools/bench_cycle.py (whole); idf/main/bench.cpp:29,145-170 (live every 1000 ms, drift-free
s_next_live += 1000); lib/ckp_gen/TableCkpGenerator.cpp:776-777 (cyc_start_us written once per wrap
in the ISR, so a repeated wrap prints the identical value: d_n = 0 exactly). Plan edit pending.

### §24 done
Files edited: `_1.Plans/21.P4-IDF-Port_plan.md` (header Rev 6 line; new §24, 24.1-24.7). No code, build or git writes.
Extra facts read: lib/patterns/builtin_tables_generated.h:1274-1294 (60-2 crank only = 120 slots/360 deg; cam
variants = 240 slots/720 deg); lib/ckp_gen/SlotPeriod.h:1-12,49 (formula; kMinRpm 10).
Rulings:
- F1 (major): row pinned to crank-only `sixty_minus_two` (cycle 0.6 s at 100 RPM, k_n in {1,2}); 100 RPM quiet
  170 lines; script reason `cycle-ge-line` for quiet k_n <= 0. Zero-pair rule, line-rate change rejected.
  The refuter's probe matched the 720-degree reading of an ambiguous row.
- A-1 (major, new): stress pair with k_n <= 0 (frozen stamp = stopped timer) passed; now FAIL reason=stall.
- F2 (major): `k >= k_s` replaced by cum_bound = J(1 + k_s/k) <= p0/2; reason=cum-bound; CYCLE line gains
  cycles_quiet/cycles_stress. "quiet >= 61 pairs" rejected.
- F3: M14 revised to 20 cases a-t; reason checked in every case; preconditions asserted; oracle cases r, s;
  big-lost case t kills per/40. All 9 survivors killed; none accepted as equivalent.
- F4 fix (exit 3 for every bad invocation). F5 accept, wording "sampled wrap".
- Gate V exit blocked on checklist row 40 until `--selftest` pass=20 fail=0 and refuter V3 mutation re-run.
Assumptions: A-R6-1 (stall counter vs stopped timer), A-R6-2 (100 RPM per=200000 accepted), A-R6-3 (modelled cases).
Commands run (read-only): sed/cat of refuter report, plan §6.8/§7/§8.5/§9/tail, bench_cycle.py, bench.cpp
ranges; grep of TableCkpGenerator.cpp, builtin tables, SlotPeriod.h; awk count of the 60-2 table (120 bytes).
CHECKS: none run (design task); selftest and mutation re-run are for platform-esp and the refuter.

## Rev 7 narrow filing (2026-12-19, HEAD 0a7ec32 + uncommitted platform-esp edits)

Task: file §12a source-tie deviation + MV4 rows; match plan cells to bench_cycle.py; record finding P.1.
Files edited: `_1.Plans/21.P4-IDF-Port_plan.md` only (header Rev 7; §6.7 step 3a; §6.8 steps 1/3/4/5, input checks,
output line; B-P4.0, B-P4.6b, B-P4.7 cells; §9 M2, new M2b, M14 row, MV4-MV4i; §12a item 7; §23.3 rows 22, 40,
46 (M25), new 26b and 47, exit sentence; §24.6 n/o; §24.7 check and gate text; new §25). Backup of rev 6:
scratchpad plan-rev6.bak (not in repo).
Inputs read: platform-esp-bench24.md, build-runner-gateV.md, diff-refute-V3-bench.md (whole); plan ranges by sed;
tools/run_pipeline.sh:595-640 and grep; idf/build_board.sh grep; bench_cycle.py:26-32,100-112,170-182 and reason grep.
Findings: P.1 major. Read beyond the build-runner row: the IDF builder also leaves `diram_used` unchecked and ignores
PIPELINE_SELFTEST_APP_LIMIT (both contrary to §6.6); fix scope in §25.3 covers all three; owner build-runner.
Selftest count stated as a rule (N = cases in table, N >= 23), not a fixed number.
Deviation from task: none beyond adding M2b (diram) and row 47 (SOURCE on a real build), both needed to prove §25.1/§25.3.
Assumption A-R7-1: FAIL path prints the limit key (verify on first run).
Commands (read-only): wc/grep/sed on plan and reports; grep/sed on run_pipeline.sh, build_board.sh, bench_cycle.py;
python3 -I scratchpad/rev7.py (assert-each-anchor-once replacement) -> ok; git status -s / log -3 (read).
CHECKS: none run (design task).
