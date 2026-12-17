# Cycle 21 — platform-esp progress (gates B1..B3)

Updated: 2026-12-17 (platform-esp).

## Gate reached
**B2 at its boundary** (stopped per orchestrator). B1 accepted with rulings R21-2/3/4 (plan §21); R21-2 is
implemented here. B3 not started.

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
  compat.cpp, fs_info.h, fs_littlefs.cpp}
- platform/esp/arduino_compat/{Arduino.h, LittleFS.h} (nine tagged names)
- boards/waveshare_p4_10in/{CMakeLists.txt, idf_component.yml, Kconfig, sdkconfig.defaults.board, partitions.csv,
  board_waveshare_p4_10in.cpp, lv_conf_board.h, display_waveshare_p4_10in.cpp, p4_rotation.h, p4_hw.c, p4_hw.h,
  p4_pins.h, jd9365_init.h}  (README.md still to write, B3/B5)
- idf/shared_warnings.allow, idf/tools/{p4_port.sh, compat_check.sh, lv_conf_parity.sh}
- .gitignore: idf/build/, idf/managed_components/, idf/sdkconfig, idf/sdkconfig.old appended

## Last build (bash idf/build_board.sh waveshare_p4_10in), gate B2
IDFBUILD waveshare_p4_10in PASS app_bytes=638656 app_partition_bytes=8388608 bootloader_bytes=23152
diram_used=90282 diram_total=572368 warnings=0 shared_warnings=4 idf=v6.0.2
Full build from clean 3 m 31 s; rebuild with regenerated sdkconfig about 1 m (A3 holds).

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
Orchestrator commits B2. Then B3: app_main twin of src/main.cpp (NVS, generator, sweep, bus, manager, UI via
ui_init, serial_cli_uart.cpp, LittleFS + pack store, capture_none.cpp), srcset.sh (D.11), D.2/D.4/D.5/D.6.
