# Plan refute, round 2: `_1.Plans/21.P4-IDF-Port_plan.md` rev 3

Reviewer: refuter (second round). Scope: closure of the 7 round-1 MAJOR findings, plus new
defects from rev 2/3. Read-only review. Sources: ESP-IDF `~/esp/esp-idf-v6.0.2`, esp_lvgl_port 2.7.2
under `spikes/idf_p4_waveshare10/managed_components`, repository files at the worktree.

Counts: critical 0, major 1, minor 4.

## Round-1 major -> closed / not closed

| Round-1 major | Verdict | Basis |
|---|---|---|
| R-IT1 timer ISR shares core 1 / level 1 with device interrupts | **Closed** (as scoped; priority deferred by R21-1, H-P4.2 decides) | Every named driver allocates at the set-up call, on the calling core: UART `uart.c:2050` in `uart_driver_install`; GPIO service `gpio.c:618-646` allocates by IPC on `isr_core_id`, fixed by the first install/enable (core 0 via `runOnCore`); I2C `i2c_master.c:1152` in `i2c_new_master_bus`; DSI bridge `esp_lcd_panel_dpi.c:277` and DW-GDMA (`dw_gdma.c:645`, reached from `esp_lcd_new_panel_dpi` -> `dpi_panel_create_dma_link:178`, line 281) in panel creation; DMA2D all channels at `dma2d_acquire_pool` (`dma2d.c:437-466`, guarded by `intr == NULL`, so later acquires allocate nothing). `lvgl_port_add_disp_dsi` (core 1 caller, step 5) only sets fields and a bridge enable bit (`esp_lcd_panel_dpi.c:714-737`); PPA is off (`LVGL_PORT_ENABLE_PPA` default n). GT911 configures its INT pin with an edge type (`esp_lcd_touch_gt911.c:156`) inside step 1 (core 0), so `isr_core_id` cannot become 1. System lines routed outside the allocator (INT WDT `int_wdt.c:180`, cache error `cache_err_int.c:66`, stack guard `hw_stack_guard.c:32`) print as `Reserved`, not `Used:`, so B-P4.3's name rule does not false-fail on them; core 1 tick is `SYSTIMER_TARGET1` (`port_systick.c:72`), allowed |
| R-IT2 no row sees a late/lost/merged alarm | **Not closed** | B-P4.6a closes the cost half. B-P4.7's estimator is broken by finding N1 below: on any P4 whose reload overhead differs from 2 ticks by >= 0.25 tick (the open question A9/K6), the 30 s quiet range rounds `k` wrongly and every residual carries a bias of about a millisecond; `lost`/`max_abs_resid_us` are then meaningless (false FAIL, and a true lost alarm is not separable) |
| R-IT3 B-P4.6 cannot resolve +-0.25 tick | **Closed with caveat** | At the stated minimum (`k x slots >= 32,000`) the rounding of `k` tolerates |delta| up to ~12 ticks at the densest setting, and `resolution_ticks` <= 0.1 needs only `k x slots >= 800`. A longer range at the densest setting (more than ~7 s for a 1-tick error) hits N1; the row is "recorded", and a wrong `k` shows as large J -> "not decided", so it fails safe |
| OR-F1 UART bytes lost during flash writes | **Closed** | `CONFIG_UART_ISR_IN_IRAM` forces `ESP_INTR_FLAG_IRAM` (`uart.c:1999-2003`); Kconfig depends only on `!RINGBUF_PLACE_ISR_FUNCTIONS_INTO_FLASH` (default n), so the ISR ringbuffer functions stay in IRAM; installed on core 0. `SetInvert` is a byte store in the generator (`TableCkpGenerator.cpp:536-541`), so B-P4.U/B-P4.7 stress does not perturb the signal |
| OR-F2 port error path releases hold over freed ctx | **Closed** (residual K15 accepted; minor N3) | In 2.7.2 a buf1/buf2 failure returns `NULL` before `lv_display_create`; only the rotation-buffer failure (`esp_lvgl_port_disp.c:449-452`) returns a live display with freed ctx and freed buf1/buf2, so drop ~0 -> detected. On success the drop is >= 3 x 81,920 (two `heap_caps_aligned_alloc` + one `heap_caps_malloc`, all `MALLOC_CAP_DMA`). P4 PSRAM heap is not DMA-capable at any priority (`heap/port/esp32p4/memory_layout.c:68`), so `MALLOC_CAP_DMA` buffers cannot silently land in PSRAM. On failure taskLVGL sees a default display and blocks in `lvgl_port_lock(0)` (portMAX_DELAY, `esp_lvgl_port.c:146-147, 225`); a blocked task does not trip the TWDT. `ui_init` returns before any LVGL call on false (`ui_shell.cpp:172`) |
| BI-F1 `app_main` twin needs Arduino header | **Closed** | Only `ArduinoClock.h`, `EdgePulseCapture.h`, `SerialLog.h` include Arduino headers among `lib/ src/ core/ ports/ include/` headers; the plan replaces all three in `app_main` (EspClock, ConsoleLog, no EdgePulseCapture) |
| BI-F2 P.2 cannot produce PARTIAL | **Closed** | NOT-RUN keyed only on `${SG_IDF_DIR}/export.sh` absence; P.2 (b)/(c) and M16 exercise both sides |

Also checked for task 1: (b) taskLVGL at priority 1 on core 0: the port loop always ends with
`vTaskDelay(1)` and waits at least one tick in `xEventGroupWaitBits` (`esp_lvgl_port.c:223-252`), so
IDLE0 runs every pass and the CPU0 idle TWDT check (spike sdkconfig: enabled, 5 s) cannot starve; no
core-0 task above priority 1 runs long in this slice (esp_timer 22 and ipc are short). No finding.
(c) heap-drop detection: see OR-F2 row; one minor (N3). (d) see N1, N2.

## Findings

### N1 (major) bench_cycle.py rounds the quiet-range cycle count against the nominal period; B-P4.7 false-fails (and cannot isolate a lost alarm) whenever the P4 reload overhead is not 2 ticks
severity: major
where:    plan §6.8 (`k = round((t_b - t_a) / (slots x p))`, `p = STAT per= / 40`); B-P4.7 (quiet range 30 s, pass/fail); also B-P4.6b for long ranges
scenario: Densest at 6000 RPM, `per=741`. The engine programs `per - kReloadOverheadTicks(2)`; if the P4's true overhead is 3 ticks, the true slot is 742 ticks (+0.135 %, exactly the case A9/K6 anticipate). Quiet range 30 s = k_true ~1,500 cycles (20 ms per 720 deg cycle; ~3,000 if 360 deg). `(t_b - t_a)/(slots x p)` = 1,500 x 1.00135 = 1,502.0 -> `k` = 1,502, so `c0` is 0.13 % short. Each 1 s line pair spans ~50 cycles: `k_n` still rounds to 50, but `r_n = 50 x (c_true - c0)` ~ +1.3 ms in every pair. Result: `J` ~1.3 ms in the quiet range, `max_abs_resid_us` ~1,300 > 9.25 and `cum_resid_us` ~ 60 x 1.3 ms -> `lost` ~ 4,000 in the stress range: B-P4.7 FAIL on a healthy board, and a real merged alarm (+18.5 us) is buried in the bias. The rounding is correct only while |delta ticks| < per / (2 k_true) = 741 / 3,000 ~ 0.25 tick for a 30 s range, i.e. only if the very quantity B-P4.6b is trying to measure is already within its own "undecided" band. M14's selftest uses a synthetic log at the nominal period and cannot catch it. For B-P4.6b the same rounding breaks once a densest-setting range exceeds ~per/(2|delta|) cycles (~370 cycles, ~7 s, for a 1-tick error); there it fails safe ("not decided").
evidence: arithmetic on the plan's formulas; auto-reload model and ISR wrap stamp verified in `lib/ckp_gen/TableCkpGenerator.cpp:244, 339, 773-777` (`esp_timer_get_time()` at forward wrap); `SlotPeriod.h` constant per F21. Not run (bench_cycle.py does not exist yet).
fix:      derive `k` (and `k_n`) from a period measured from the data, not from `per`: e.g. first estimate `c1` from the shortest adjacent pairs (`(t_{n+1}-t_n)/round((t_{n+1}-t_n)/(slots x p))` where that span is < per/(2 x 2 ticks) cycles), then iterate `k = round((t_b - t_a)/c1)`; add an M14 case with a synthetic log whose true slot is 742 and 743 ticks while `per=741` and require `lost=0`, small residuals.

### N2 (minor, plausible) B-P4.7's `|cum_resid_us| <= 9.25` sits near the estimator's own noise floor
severity: minor
where:    §6.8, B-P4.7
scenario: `esp_timer_get_time` is integer us, so each stamp has up to 1 us quantisation plus ISR latency jitter J. `c0` from a 30 s quiet range carries an error of up to 2J/k_q per cycle; the 60 s stress range spans ~2 k_q cycles, so `cum` gets up to 4J from `c0` plus 2J from its own end stamps: 6J. With J = 1.5 us (plausible at level 1 sharing core 1 with the tick and cross-core interrupts) the bound is 9 us; J = 2 us gives 12 us > 9.25: FAIL with no alarm lost. Nothing in the row bounds J or scales the limit.
evidence: arithmetic; J on the P4 not measured (plausible).
fix:      make the quiet range at least as long as the stress range (or fit c0 over both ends), and state the `cum` limit as `max(9.25, k x J-based bound)` or require `J` <= 1 us as a precondition reported in the CYCLE line.

### N3 (minor) Port check threshold is hard-coded at 3 x 81,920 while deviation 12a item 3 allows smaller draw buffers
severity: minor
where:    §6.3 step 6 (`f0 - f1 >= 3 x 81,920`) vs §12a item 3 (`LCD_DRAW_LINES` below 32 without a ruling)
scenario: normal image hits `bufs_fit=0`, the agent applies 12a.3 with 24 lines (61,440 B buffers); the port succeeds, drop ~184 KB < 245,760 -> `display=fail reason=port_alloc`, lock kept for ever, UI off on a working board. Same if the pre-flight block size follows `CONFIG_SG_FAULT_DRAW_LINES` and the check does not.
evidence: plan text read; buffer sizes from `esp_lvgl_port_disp.c` (buffer_size x color_bytes, three allocations).
fix:      state the threshold as 3 x (the configured buffer bytes) from the same constant the pre-flight uses.

### N4 (minor) D.11 "exactly the list" cannot hold as written
severity: minor
where:    §6.2 "Not compiled for the P4"; D.11
scenario: `srcset.sh` compares every `.cpp` the PlatformIO filter builds against the P4 compile set. The PIO filter (`platformio.ini:41`) includes `../boards/jc4827w543/` (`board_jc4827w543.cpp`, `display_jc4827w543.cpp`), which the P4 never compiles but which are absent from the list; conversely `core/sig_edit` is in the list but not in the PIO set, and `lib/clock_arduino`, `lib/log_serial` contain no `.cpp`. D.11 then reports a mismatch on a correct build, or the script gets an unwritten exemption.
evidence: `ls boards/jc4827w543 lib/clock_arduino lib/log_serial`; `platformio.ini:41`.
fix:      list the S3 board files (or "the other board's component") in the not-compiled list and drop entries that the PIO set does not contain.

### N5 (minor) Loop D on main becomes permanently PARTIAL in cloud sessions after cycle 21 merges first
severity: minor
where:    §4 D16, §12b item 3; AGENTS.md §6 (cloud env installs PlatformIO only)
scenario: §12b allows cycle 21 to merge first; afterwards every cloud-session `--firmware` run is `PARTIAL` (exit 4), so a cycle-20 gate that requires loop D PASS cannot pass in the cloud; §12b only demands a "recorded reason".
evidence: plan and AGENTS.md read.
fix:      state in §12b which environment gives the loop-D verdict for cycle-20 gates after the merge.

## Checked, no defect

- D20: `SIGGEN_USE_LITTLEFS` appears only in `PatternStorage.cpp`, `LittleFSInit.cpp`, `store_fw.cpp` (.cpp files; the two headers mention it in comments only), so the per-file define creates no ODR split. `store_fw.cpp:83-87` uses only `mountpoint/totalBytes/usedBytes`; `pack_file_lfs.cpp` has no macro. The no-FS `PatternStorage` path is plain stubs (`PatternStorage.cpp:391-411`).
- Compat counts: 9 names + 7 at B4 = 16; includes 6 + 1 = 7. Shared files use no further Arduino names (`Serial` in AppHost, Sweep, lv_pool_alloc only; CaptureRecorder needs exactly the B4 seven).
- runOnCore helpers do not threaten the heap-drop window: IDLE0 runs at least every taskLVGL pass before the display exists.

## Not checked (turn limit)

- `idf/tools/compat_check.sh`, `srcset.sh`, `lv_conf_parity.sh` behaviour (do not exist yet).
- Whether `uart_vfs_dev_use_driver` + 4096 B TX ring interacts with `esp_intr_dump(stdout)` output size (dump ~ 2 x 128 lines) and `consoleFlush` 200 ms.
- GPTimer behaviour on a held-off auto-reload alarm on the P4 (A18) - hardware.
- B-P4.U `queue full` acks when 25 `invert` commits arrive in 1 s (Dispatch.cpp:640).
- Bench note from the coordinator context: the user reports the GPIO28-GPIO31 jumper (header pins 26-18) has been fitted already; the plan says every row before B-P4.L1 runs without it. §20 notes no capture interrupt fires while loop-back is off; the pin read-back row was not re-checked against a fitted jumper.

## Verification (commands run)

- `sed`/`grep` reads of the IDF and esp_lvgl_port files cited above: results as stated.
- No build, no pipeline loop, no board access. All §8.5/§13 rows: hardware-deferred.
