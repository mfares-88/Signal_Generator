# Cycle 21 gate V - diff refute, lens board-independence (+ S3 non-regression)

Diff: c21-base..HEAD (90e02cc). Status: FINAL (turn limit; unchecked items listed at the end).
Counts: critical 0, major 0, minor 8.

## S3 non-regression (verified)
- `git diff --stat c21-base..HEAD` against platformio.ini:41 build_src_filter (src/, core/{app_core,sig_model,
  sig_codec,sig_compile,rec_store,link_proto,link_ws,app_profile}, boards/jc4827w543/) plus lib/, include/, ports/:
  the only file touched is ports/board.h, +5 lines, all `//` comments (start hold; timeout_ms 0). include/lv_conf.h
  and every lib/ file unchanged. .gitignore adds only idf/ paths. sim/lvgl and tools/ changes are not in the image.
- Worktree note (not in HEAD): `M test/native_tests.manifest`, `?? test/test_board_waveshare_p4_10in.cpp` are
  uncommitted; neither is compiled into the S3 image.

## Board independence (verified, no finding)
- No GPIO literal outside boards/waveshare_p4_10in/ (grep of platform/esp, idf/main, idf/components, idf CMake and
  sdkconfig files). app_main.cpp takes pins from board::signalPins(); bench.cpp uses only pins passed in.
- `#if CONFIG_SG_BENCH` appears only in idf/main/app_main.cpp and the board's display file; the condition is the
  build variant, not a board or chip. No CONFIG_* in core/, lib/, src/, include/, ports/.
- core/ (sg_core) has no IDF REQUIRES and keeps -Werror.
- UI on the P4 runs LVGL event callbacks in the esp_lvgl_port task, not the main task. app_bus::call refuses callers
  other than the begin() task (src/app_bus.cpp:308), but the only callers are lib/app_host (serial CLI, main task);
  the UI uses submit. No reachable defect. Recursive port mutex makes ui_task_handler's lock + pump-unlock balanced.
- WiFi absence: LinkMode::Unavailable handled by screen_wifi.cpp:318/342/350.
- Compat table (16 names), compared with arduino-esp32 3.3.13 behaviour: micros/millis are the low 32 bits of
  esp_timer_get_time (same wrap); delay = vTaskDelay(pdMS_TO_TICKS) at FREERTOS_HZ=1000 (same as ms/portTICK);
  CHANGE=3 -> GPIO_INTR_ANYEDGE; INPUT=0x01; digitalRead and micros in IRAM, GPIO_CTRL_FUNC_IN_IRAM=y; delay is used
  in task context only (CaptureRecorder.cpp:95); LittleFS.mountpoint returns nullptr when not mounted, as Arduino.
- D.10: lv_conf_parity.sh run on a copy of compile_commands.json: diff=0 allowed=5 compared=284. The 4 skipped
  macros: LV_CONF_SKIP and LV_CONF_INCLUDE_SIMPLE are inert once LV_CONF_PATH is defined
  (lv_conf_internal.h:50-57, 3734 only adds an MSVC define); the two include guards are not configuration.
- -u sg_lv_pool_alloc: INTERFACE link option on sg_app only; acceptable.
- Loop D PARTIAL: only when ${SG_IDF_DIR}/export.sh is absent; any builder non-PASS is FAIL; verdict order kept.

## Findings
1. minor | idf/flash_board.sh:53-56 | The PASS check reads the last IDFBUILD line of build_board.log but never ties it
   to the images it flashes (no size, hash or mtime compare with the app_bytes of that line). Scenario: PASS build,
   then `idf.py -B idf/build/waveshare_p4_10in build` after an edit (log untouched) -> the new, ungated image is
   flashed. Evidence: read; build_board.sh checks image freshness, flash_board.sh does not.
2. minor | idf/flash_board.sh:109 | `sha256sum -c <name>.sha256` passes if the .sha256 file lists any other existing
   file whose hash matches; it is not checked that it names BACKUP_FILE. Evidence: read; plausible scenario.
3. minor | boards/waveshare_p4_10in/flash.conf FIRST_ERASE vs flash_board.sh:142-147 | The erase ranges are not
   compared with the nvs/spiffs entries of the built partition table (only the app partition is). A later edit of
   partitions.csv makes `--first` erase the wrong region and leave the real FS. Evidence: read.
4. minor | platform/esp/sg_platform/platform.cpp:31-33 | r.gpio_isr is computed and dropped; platformBegin returns
   r.console only. If gpio_install_isr_service fails, captureStart returns true while attachInterrupt silently
   does nothing (compat.cpp:117-122 ignores errors) -> capture never records, no log line. Arduino logs an error.
   Evidence: read.
5. minor | boards/waveshare_p4_10in/display_waveshare_p4_10in.cpp:261-264 vs ports/board.h (new comment
   "timeout_ms 0: one attempt, no wait") | 0 is mapped to lvgl_port_lock(1), i.e. a wait of up to one tick, not
   "no wait". No shared caller passes 0 today (ui_shell.cpp:334 passes 20). Evidence: read; tick conversion of
   lvgl_port_lock from memory (plausible).
6. minor | platform/esp/sg_platform/compat.cpp:56-66 | Serial.printf cuts output at 127 bytes; arduino-esp32
   Print::printf allocates for longer text. Only caller (src/lv_pool_alloc.cpp:46) is shorter today; a longer
   shared printf would be silently truncated on the P4 only. Evidence: read.
7. minor | platform/esp/sg_platform/compat.cpp:102-103 | pinMode computes `1ULL << pin` with no range check (UB for
   pin >= 64); arduino-esp32 validates the pin. Unreachable with the board's capture pin 31. Evidence: read.
8. minor | idf/tools/lv_conf_parity.sh:105-108 | The 5 ALLOWED names may take any value; a wrong assert handler or
   pool hook value would still give diff=0. Evidence: read.

## Not checked (turn limit)
- Bodies of p4_hw.c, bench.cpp, bench_board.cpp, serial_cli_uart.cpp, srcset.sh, bench_cycle.py, tools/capture.
- build_board.sh and loops C/D not re-run by this reviewer; warning-regex coverage reviewed by reading only (it
  depends on absolute $REPO paths in GCC output; linker warnings are not counted).
- Concurrent pipeline runs sharing idf/build/<board> (plausible race on the stale-image check), not tested.
