# Cycle 21 — platform-esp progress (gates B1..B3)

Updated: 2026-12-17 (platform-esp).

## Gate reached
**B5 at its boundary** (B4 and B5 done in one run, per orchestrator). B3 committed (9d1ee4a). Next gate is V
(orchestrator / refuters) and then F (first flash, orchestrator).

## B4 rows (2026-12-17)
- D.1  normal image `IDFBUILD waveshare_p4_10in PASS app_bytes=983808 app_partition_bytes=8388608 bootloader_bytes=23152 diram_used=117130 diram_total=572368 warnings=0 shared_warnings=4 idf=v6.0.2`
  (DIRAM +5,394 B against B3: CaptureRecorder's 1,024-edge ring in .bss)
- D.8  `COMPAT names=16 expected=16 unknown=0 includes=7 outside_sg_app=0 direct=0` (also on the bench build)
- D.11 `SRCSET s3=73 missing=9 expected=9 unexpected=0 extra_missing=0 stubs=-` (capture_none.cpp out of the build)
- Capture ISR path in IRAM (nm): onEdge 4ff02b3a, sgGpioTrampoline 4ff02aaa, digitalRead 4ff02aba,
  gpio_get_level 4ff0441e, micros 4ff02aac; D.5 still four 4ff lines.
- Implementation: 7 names in Arduino.h (pinMode, INPUT, digitalRead, attachInterrupt, CHANGE, detachInterrupt,
  digitalPinToInterrupt; Arduino's signatures and values 0x01 / 0x03); bodies in compat.cpp over gpio_config,
  gpio_get_level (IRAM), gpio_set_intr_type(ANYEDGE), gpio_isr_handler_add/remove with an IRAM trampoline (the
  Arduino handler is the service's arg). The constants are a BEGIN/END block compared by compat_check.sh.
  platformBegin installs gpio_install_isr_service(0) on core 0 (no IRAM flag, D15); gpio_isr_handler_add enables
  the pin on the service's core (gpio.c:572), so the capture interrupt is on core 0 (I10).
  capture_none.cpp kept in the tree for cut C-CAP (not built). D.7: `c.pin_bit_mask = 1ULL << pin` matched the
  regex (a mask from a variable, not a pin number); written through a named local.

## B5 rows (2026-12-17)
- Bench build `bash idf/build_board.sh waveshare_p4_10in bench` -> `IDFBUILD waveshare_p4_10in PASS app_bytes=988624 app_partition_bytes=8388608 bootloader_bytes=23152 diram_used=117332 diram_total=572368 warnings=0 shared_warnings=4 idf=v6.0.2`
  (CONFIG_SG_BENCH=y; bench:: and p4BenchStart linked; none in the normal image)
- Fault build `... fault` -> PASS, same figures, CONFIG_SG_FAULT_DRAW_LINES=400, image differs from bench.
- flash_board.sh --check-only (no port opened: `--chip-id-file` = captures/cycle19/C19-B-P4.1-chip-id.log of the
  main tree, P4_BACKUP_DIR = main tree's captures/p4-backup): normal, bench, fault -> `FLASH-CHECK OK ... port=/dev/ttyACM2`,
  exit 0. M9 (scratch copy without the marker) exit 2; M13 (empty sysfs) exit 2; M1 (scratch build whose app
  header and sdkconfig carry 300..399) exit 2 "app image revision range 300..399, board 100..199"; a port argument
  exit 2; missing backup exit 2; last build line FAIL exit 2.
- bench_cycle.py --selftest -> `SELFTEST pass=7 fail=0`: (a)(b)(c) PASS lost=0 max 2.02 us, ticks_per_slot
  741.0000 / 742.0000 / 743.0000; (d) lost=1 FAIL; (e) lost=0 FAIL reason=late (max 18.0); (f) quiet_clean=0
  NOT-DECIDED (J 18.7); (g) quiet_clean=0 NOT-DECIDED (J 8.0).

## B5 implementation notes
- idf/main/bench.{h,cpp} (built only with CONFIG_SG_BENCH; app_main calls it under `#if CONFIG_SG_BENCH`, the
  build variant, not a board/chip condition; D.7b 0): `[bench] reset reason=<n> name=<text>` (R21-3) after the
  heap line; pin test before gen.begin from board::signalPins() (outputs INPUT_OUTPUT read back low/high; the
  ckp line adds `cap=31 cap_lo cap_hi` read from the capture input, no pull, for the fitted GPIO28-GPIO31 jumper);
  `isr_data gen_internal psram_delta_begin free_internal_before_begin` around begin; after setup `live` every 1 s
  (app_bus::readLive, engine cycleStartUs, slots from readActiveTable with cap 0), `mem` every 10 s
  (min_internal, stk_main, stk_mgr, loop_max_ms of the last 10 s), `intr` + esp_intr_dump(stdout) once at 5 s.
- boards/waveshare_p4_10in/bench_board.cpp + p4_bench.h: task sgbench created by uiRuntimeStart after the true
  return only (so B-P4.F has no rot line); `board stk_lvgl stk_bench` every 10 s (taskLVGL found by name);
  at 20 s p4RotationSet(other) -> `[bench] rot=<n> applied_ms=<n> ok=<0|1>`. p4RotationGet added.
- idf/flash_board.sh <board> [bench|fault] [--first] [--check-only [--chip-id-file f]]: steps of §6.7; board
  facts in boards/<board>/flash.conf (chip, chip id 18, rev 100..199, offsets, boot max 0x6000, first-erase
  ranges, backup file) so M1 is refused independently of the build's own sdkconfig; port only from p4_port.sh;
  every esptool call has --chip; prints app sha256. SG_BUILD_ROOT override for scratch mutation tests.
- idf/sdkconfig.fault + `fault` variant in build_board.sh and idf/CMakeLists.txt (row B-P4.F).
- bench_cycle.py: §6.8 exactly; exit 0 PASS / 1 FAIL / 2 NOT-DECIDED / 3 input; synthetic logs from fixed
  seeds wrap the 32-bit counter mid-run. Deviation: the self-test quiet range is 61 s (stress 60 s) so that
  k >= k_s holds for every phase (§6.8 step 4 "at least as long"); M14 text says 60 s + 60 s. The bench rows
  should likewise take a quiet range one line longer than the stress range.

## B3 rows (2026-12-17)
- D.1  `IDFBUILD waveshare_p4_10in PASS app_bytes=982432 app_partition_bytes=8388608 bootloader_bytes=23152 diram_used=111736 diram_total=572368 warnings=0 shared_warnings=4 idf=v6.0.2` -> PASS
- D.2  every value of §8.2 present once in idf/build/waveshare_p4_10in/sdkconfig, with the R21-3 console lines
  (CUSTOM=y, NUM=0, TX_GPIO=37, RX_GPIO=38, BAUDRATE=921600; no UART_DEFAULT=y) and the ten LITTLEFS values;
  BSS/XIP grep = 0 -> PASS
- D.4  partition 8,388,608; app 982,432 <= 2,097,152; bootloader 23,152 <= 24,576; DIRAM 111,736 <= 180,000 -> PASS
  (report lines of §11: app 1,400,000, DIRAM 150,000 - both under)
- D.5  `4ff02ab8 T _ZN17TableCkpGenerator7onAlarm...`, `4ff02d90 T dedic_gpio_bundle_write`,
  `4ff01ff2 T esp_timer_impl_get_time`, `4ff02aaa T micros` -> four lines, all 4ff -> PASS
- D.6  0 -> PASS
- D.11 `SRCSET s3=73 missing=10 expected=10 unexpected=0 extra_missing=0 stubs=capture_none.cpp:awaiting B4` -> PASS
  (the ten = the nine of §6.2 + CaptureRecorder.cpp until B4)
- Still green: D.7 0, D.7b 0, D.8 names=9 ... direct=0, D.10 diff=0 allowed=5.
- Mutation M6 (Sweep.cpp dropped from a copy of compile_commands.json) -> `missing=11 extra_missing=1`, rc=1.

## B3 implementation notes
- idf/main/app_main.cpp: the twin of src/main.cpp (setup/loop order kept): platformBegin; port setters; banner
  `[boot] === Signal Generator (waveshare_p4_10in) ===`; flash/psram/heap lines (esp_flash_get_size,
  esp_psram_*, heap_caps); initLittleFS + smoke test (fs_littlefs.cpp); NvsStore::begin (it calls
  nvs_flash_init, NvsStore.cpp:197-211) and loadAll; generator begin from the main task (core 1); sweepInit;
  live source; ui_init (board start hold) and the lvgl pool line; executor, bus, stored list, storeFwBegin with
  player.running; manager task core 1 prio 3 12,288 B; execBoot; serialCliBegin; `[boot] wifi:    not in this
  image` + LinkMode::Unavailable once; first UI values. Loop: ui_task_handler, serialCliPoll, 10 ms.
  ExecPorts.net = app::NetOps{} (null). No EdgePulseCapture, no board-private or capture header, no pin number.
- serial_cli_uart.cpp (sg_platform): app::SerialIo over console_uart (ready = driver installed; available = RX
  ring + held byte; peek holds one byte). UART driver installed on core 0 with UART_ISR_IN_IRAM (driver adds the
  IRAM flag itself).
- capture_none.cpp: every CaptureRecorder.h function false / no-op / "" (until B4).
- sg_app now REQUIRES (public) esp_driver_gpio, esp_driver_gptimer, esp_timer, freertos: TableCkpGenerator.h,
  included by app_main, includes driver/gptimer.h (first B3 build failed on that).
- R21-3: CONFIG_ESP_CONSOLE_UART_BAUDRATE=921600 moved from idf/sdkconfig.defaults to the board defaults.
- boards/waveshare_p4_10in/README.md written (pins with header numbers, display/touch facts, what is verified).

## B1 rows (2026-12-17, accepted with rulings R21-2/3/4)
D.1 PASS app_bytes=201488 diram_used=80634 (then warnings=4 -> R21-2 form warnings=0 shared_warnings=4);
D.3 lock with the 7 pins (+cmake_utilities 0.5.3), uncommitted until the orchestrator commits; D.7 0; D.7b 0;
D.8 names=9 expected=9 unknown=0 includes=7 outside_sg_app=0 direct=0; D.9 REQUIRES 0 / -Werror 1;
M10, M10b, M13 caught; p4_port.sh -> /dev/ttyACM2.

## B2 rows (2026-12-17)
- D.1  `IDFBUILD waveshare_p4_10in PASS app_bytes=638656 app_partition_bytes=8388608 bootloader_bytes=23152 diram_used=90282 diram_total=572368 warnings=0 shared_warnings=4 idf=v6.0.2` -> PASS (R21-2 form)
  (B2 app_main = banner + board::uiRuntimeStart + lock/pump/unlock loop, no screens: it links the display path,
  esp_lvgl_port, LVGL with the PSRAM pool hook. The UI screens compile in sg_app; B3 links them via ui_init.)
- D.10 `LVPARITY diff=0 allowed=5 compared=284` (allowed: LV_ASSERT_HANDLER, LV_ASSERT_HANDLER_INCLUDE,
  LV_MEM_POOL_INCLUDE, LV_MEM_POOL_ALLOC, LV_CONF_PATH). LV_USE_QRCODE equal (R21-4).
- Still green: D.7 0, D.7b 0, D.8 `COMPAT names=9 expected=9 unknown=0 includes=7 outside_sg_app=0 direct=0`.
- Mutations (scratch copies under ~/.cache/sg-c21/): M5 (MONTSERRAT_20=0 in a copy of lv_conf_board.h) ->
  `LVPARITY diff=1 names=LV_FONT_MONTSERRAT_20` rc=1; M17 (unused static fn in sg_platform) -> FAIL
  warnings=1 msg=new-code-warnings; M18 (allowlist line 1 removed) -> FAIL msg=new-shared-warning(StoredDir|1>0);
  M19 (a duplicated truncating snprintf in NvsStore.cpp) -> FAIL shared_warnings=5
  msg=new-shared-warning(NvsStore|-Wformat-truncation|3>2). (A first M19 attempt with an unused buffer gave no
  warning, the compiler dropped it; the second form is the one recorded.) The "stale entry" direction is the
  same comparison with the sign reversed; not separately mutated.

## B2 implementation notes
- R21-2: idf/shared_warnings.allow (3 lines, file|flag|count); build_board.sh counts unique file:line:col:flag
  warnings, `warnings` = idf/, platform/esp/, boards/<board>/ (and any other repo file not shared),
  `shared_warnings` = core/ lib/ src/ include/ ports/; FAIL on new-code warnings, on any (file,flag) count above
  the list (new-shared-warning) or below it (stale-entry-remove-it), or an unreadable list.
- Display: display_waveshare_p4_10in.cpp implements §6.3 steps 1-7 (core-0 bring-up via runOnCore; port init
  core 0 / prio 1 / 16,384 B; start hold; pre-flight 3 x (B + 4,096) with the port's calls and caps; f0-f1 >= 3B
  check keeping the lock for ever on failure; rotation from NVS board/rot or CONFIG_SG_ROTATION_DEFAULT=90;
  indev; 1280x800 check). One extra exit not in §6.3: display created and valid but resolution/default display
  differs from caps() -> lock released (buffers are valid), `display=fail reason=resolution`, false.
  p4RotationSet / p4Display in board-private p4_rotation.h. The sgbench task hook is left for B5.
- Layout deviation: the spike's bring-up (backlight, panel, touch, touch read cb) is in **p4_hw.c (C)** with
  p4_hw.h, because jd9365_init.h's compound literals are not valid C++. p4_pins.h and jd9365_init.h are the
  spike's files with only the header comment changed (diff of everything from #pragma once: identical).
- Link: LVGL's lv_mem_core_builtin.c calls sg_lv_pool_alloc (src/lv_pool_alloc.cpp in sg_app), but the managed
  LVGL component does not require sg_app -> undefined reference. Fixed with the IDF idiom
  `target_link_libraries(sg_app INTERFACE "-u sg_lv_pool_alloc")` (§12a item 2).
- lv_conf_parity.sh: compares after expansion (CONFIG_* replaced by the Kconfig value of the same run; char
  constants as numbers: LV_FS_DEFAULT_DRIVE_LETTER is CONFIG_...=0 on the P4 and '\0' in the sim). Not compared,
  as file-selection macros inert under LV_CONF_PATH: LV_CONF_BOARD_H, LV_CONF_SIM_H (wrapper guards),
  LV_CONF_INCLUDE_SIMPLE (LVGL's esp.cmake), LV_CONF_SKIP (Kconfig default). Architect to confirm.
- R21-3: console as built; ESP_CONSOLE_UART_BAUDRATE=921600 stays in idf/sdkconfig.defaults (effective only with
  the board's CUSTOM selection). `[bench] reset reason=` is a B5 item.

## What exists (all new, platform-esp territory)
- idf/CMakeLists.txt, idf/sdkconfig.defaults, idf/sdkconfig.bench, idf/build_board.sh
- idf/main/{CMakeLists.txt, idf_component.yml, Kconfig.projbuild, app_main.cpp (B1: banner only)}
- idf/components/sg_core/CMakeLists.txt, idf/components/sg_app/CMakeLists.txt (no UI files yet)
- platform/esp/sg_platform/{CMakeLists.txt, platform.*, core_run.*, console_uart.*, EspClock.h, ConsoleLog.h,
  compat.cpp, fs_info.h, fs_littlefs.cpp, serial_cli_uart.cpp, capture_none.cpp (C-CAP only)}
- idf/main/{bench.h, bench.cpp}, idf/sdkconfig.fault, idf/flash_board.sh, idf/tools/bench_cycle.py
- platform/esp/arduino_compat/{Arduino.h, LittleFS.h} (nine tagged names)
- boards/waveshare_p4_10in/{CMakeLists.txt, idf_component.yml, Kconfig, sdkconfig.defaults.board, partitions.csv,
  board_waveshare_p4_10in.cpp, lv_conf_board.h, display_waveshare_p4_10in.cpp, p4_rotation.h, p4_hw.c, p4_hw.h,
  p4_pins.h, jd9365_init.h, README.md, bench_board.cpp, p4_bench.h, flash.conf}
- idf/shared_warnings.allow, idf/tools/{p4_port.sh, compat_check.sh, lv_conf_parity.sh, srcset.sh}
- .gitignore: idf/build/, idf/managed_components/, idf/sdkconfig, idf/sdkconfig.old appended

## Last build, gate B5
normal: app_bytes=983808 diram_used=117130; bench: app_bytes=988624 diram_used=117332; fault: as bench.
All: bootloader 23152, warnings=0 shared_warnings=4, idf=v6.0.2. (B3 982,432 / 111,736; B2 638,656 / 90,282.)

## Deviations (plan 21 §12a item 1, recorded)
GCC 15.2 at -O2 flags three shared files the S3 compiler does not; -Werror (IDF default) made them errors.
- lib/app_exec/StoredDir.cpp:17 -Wstringop-truncation (strncpy n-1 + explicit terminator) -> -Wno-error=stringop-truncation (1 warning)
- lib/storage/NvsStore.cpp:292,294 -Wformat-truncation (bounded snprintf) -> -Wno-error=format-truncation (2 warnings)
- lib/storage/NvsStore.cpp:164 -Wunused-function (nvsSetU16), already a warning under IDF defaults (1 warning)
Total 4 warnings, all in shared S3 files that may not be edited (I1). RULING NEEDED: D.1/B1 require warnings=0;
12a item 1 only allows -Wno-error=<name>, which keeps them visible. Options: (a) count only new code,
(b) allow -Wno-<name> per shared file, (c) fix the shared files in the S3 slice.
- §12a item 2: LINK_INTERFACE_MULTIPLICITY 3 on sg_platform (sg_app <-> sg_platform cycle).
- Deviation 3 (not in §12a, needs acknowledgement): §6.2 says ESP_CONSOLE_UART_DEFAULT=y, but then
  esp_stdio/Kconfig:150-155 hides ESP_CONSOLE_UART_BAUDRATE (fixed 115200; the build log said "user-set value 921600
  ... not visible"). Board defaults now use ESP_CONSOLE_UART_CUSTOM=y + ESP_CONSOLE_UART_CUSTOM_NUM_0=y; TX/RX stay
  at the P4 Kconfig defaults 37/38. Consequence: the bootloader also prints at 921,600.
- Design note: compat.cpp may not include Arduino.h (I7, D.8 direct=0), so it repeats the two classes token for
  token between BEGIN/END markers; compat_check.sh compares them (comments stripped) and fails on a difference.
- Design note: compat getters LittleFS.* call fsMountpoint/fsTotalBytes/fsUsedBytes (sg_platform/fs_info.h),
  defined by fs_littlefs.cpp (fs_none.cpp under cut C-FS).

## Gate V fixes (diff reviews V-isr, V-board, V-races: 0 critical, 0 major, 14 minor)
1. build_board.sh writes build_board.images on PASS (line 1 = the IDFBUILD line, then `IMAGE <off> <sha256>
   <file>` per flasher_args.json entry; write failure -> FAIL msg=image-record-failed). flash_board.sh requires
   line 1 == last IDFBUILD line of build_board.log and re-hashes every image; mismatch -> exit 2.
2. flash_board.sh derives the nvs + spiffs data partitions from the built partition-table.bin and refuses when
   FIRST_ERASE differs (value, order or count).
3. The backup .sha256 must name exactly BACKUP_FILE (a `*` binary marker accepted) before sha256sum -c.
4. platformBegin keeps the gpio_install_isr_service esp_err_t, prints `[platform] gpio isr service failed: <err>`
   once, exposes platformGpioIsrReady(). compat attachInterrupt checks pin/handler/mode, the service, and both
   driver results; any error prints `[CAP] attachInterrupt pin=<n> failed: <err>` (per attempt). captureStart
   cannot learn of it: Arduino signature is void and CaptureRecorder.cpp:77-79 returns true regardless.
5. No genuine try-lock in esp_lvgl_port 2.7.2 (esp_lvgl_port.h:86-157 exposes lock/unlock only; the mutex is
   static; esp_lvgl_port.c:142-147: 0 -> portMAX_DELAY, n -> pdMS_TO_TICKS(n)). uiRuntimeLock(0) maps to 1:
   one attempt that may wait to the next tick (<= 1 ms at HZ 1000). Documented in the board file. board.h's
   "one attempt, no wait" is true on the P4 only to that 1-tick bound: RULING NEEDED (firmware-core owns board.h).
   No caller passes 0 (ui_shell.cpp:334 passes 20).
6. Port check threshold 3B -> 2B (kPortCheckBytes = 163,840 B). Success drops >= 3B; every port error path frees
   all its buffers (esp_lvgl_port_disp.c:448-470), so the error drop is < B. A concurrent free/alloc of a whole B
   in the window is needed to flip it. Deviation from §6.3 step 6 wording (3B): needs architect acknowledgement.
7. console_uart.h: receive bound stated (4,096 B ring ~ 44 ms at 921,600; no read while the main task waits in
   app_bus::call for a manager NVS/LittleFS write or in ui_task_handler; overflow dropped; one command at a time).
8. Serial.printf: >= 128 B is formatted again into an exact-size heap block (va_copy); only on malloc failure is
   it cut, marked " [cut]". pinMode/detachInterrupt return on !GPIO_IS_VALID_GPIO (hal/gpio_types.h:21).
9. lv_conf_parity.sh: the 5 ALLOWED names must have their expected P4 and SIM values (table in the script), else
   they count in diff. Also: the build-dir argument is made absolute (a relative path made the P4 preprocess
   empty -> diff=280, fail-safe but wrong) and an empty P4 macro set is a hard error.
Accepted, not fixable here: F26 - on its error path esp_lvgl_port 2.7.2 writes into the freed display context
before returning (lvgl_port_add_disp_dsi after lvgl_port_add_disp_priv); the pre-flight (step 4) is the guard.

### Gate V figures (all bootloader 23,152, warnings=0, shared_warnings=4, idf=v6.0.2)
normal app_bytes=984,320 diram_used=117,130 app sha256 77b52f75...2790; bench 989,120 / 117,332 (362c1b9f...706a);
fault 989,120 / 117,332 (68674a3e...90df, CONFIG_SG_FAULT_DRAW_LINES 400).
Checks: D.7 0, D.7b 0, compat names=16 (normal, bench, fault), srcset missing=9 unexpected=0, LVPARITY diff=0
allowed=5 compared=284 (all three), flash_board --check-only --chip-id-file OK x3 (rev v1.3, 100..199).
Mutations (scratch ~/.cache/sg-c21/mut-v, all exit 2 unless noted): M9, M13, M1a (header 300..399 unrecorded ->
caught by hash), M1 (header 300..399 rehashed -> revision), M1c (chip v3.0), MV1 app changed, MV1b bootloader
changed, MV1c no images record, MV1d record of an older build, MV1e last build FAIL, MV2 FIRST_ERASE size/order/
missing, MV3 .sha256 names other / two files; MV3c `*name` form accepted (exit 0). lv_conf_parity mutations:
sim assert handler, pool hook defined on sim, sim conf path -> diff=1 exit 1 each.

## Next step
Orchestrator commits the gate V fixes; gate F first flash:
`P4_BACKUP_DIR=<main tree>/captures/p4-backup bash idf/flash_board.sh waveshare_p4_10in bench --first`.
Earlier: orchestrator commits B4+B5; gate V (run_pipeline --all, S and D rows, mutations, refuters); gate F first flash:
`P4_BACKUP_DIR=<main tree>/captures/p4-backup bash idf/flash_board.sh waveshare_p4_10in bench --first`.
