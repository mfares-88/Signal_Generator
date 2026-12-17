# Cycle 21 — platform-esp progress (gates B1..B3)

Updated: 2026-12-17 (platform-esp).

## Gate reached
**B3 at its boundary** (stopped per orchestrator). B1+B2 committed (2d367de). B4/B5 not started.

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
  compat.cpp, fs_info.h, fs_littlefs.cpp, serial_cli_uart.cpp, capture_none.cpp}
- platform/esp/arduino_compat/{Arduino.h, LittleFS.h} (nine tagged names)
- boards/waveshare_p4_10in/{CMakeLists.txt, idf_component.yml, Kconfig, sdkconfig.defaults.board, partitions.csv,
  board_waveshare_p4_10in.cpp, lv_conf_board.h, display_waveshare_p4_10in.cpp, p4_rotation.h, p4_hw.c, p4_hw.h,
  p4_pins.h, jd9365_init.h, README.md}
- idf/shared_warnings.allow, idf/tools/{p4_port.sh, compat_check.sh, lv_conf_parity.sh, srcset.sh}
- .gitignore: idf/build/, idf/managed_components/, idf/sdkconfig, idf/sdkconfig.old appended

## Last build (bash idf/build_board.sh waveshare_p4_10in), gate B3
IDFBUILD waveshare_p4_10in PASS app_bytes=982432 app_partition_bytes=8388608 bootloader_bytes=23152
diram_used=111736 diram_total=572368 warnings=0 shared_warnings=4 idf=v6.0.2
(B2: app 638,656 / DIRAM 90,282; B1: 201,488 / 80,634.)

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

## Next step
Orchestrator commits B3. Then B4 (capture through the 7 compat GPIO names; gpio_install_isr_service on core 0 in
platformBegin; D.8 names=16; D.11 without capture_none) and B5 (bench image: bench.cpp, bench_board.cpp with
sgbench + `[bench] reset reason=` (R21-3), flash_board.sh, bench_cycle.py with --selftest M14).
Note: ports/board.h shows an uncommitted comment-only diff in this worktree (firmware-core K1), not mine.
