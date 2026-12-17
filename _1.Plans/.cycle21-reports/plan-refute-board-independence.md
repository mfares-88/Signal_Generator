# Plan 21 rev 1 - refuter, lens board-independence (plus build feasibility, S3 non-regression, merge order)

Read-only review of `_1.Plans/21.P4-IDF-Port_plan.md` rev 1. Sources read: plan, scout inventory,
`src/main.cpp`, `src/exec_ports_esp.cpp`, `src/lv_pool_alloc.cpp`, `lib/app_host/AppHost.cpp`,
`lib/sweep/Sweep.cpp`, `lib/link_fw/store_fw.cpp`, `lib/ckp_capture/*`, `lib/ui_lvgl/serial_cli.*`,
`include/lv_conf.h`, `sim/lvgl/{lv_conf_sim.h,CMakeLists.txt}`, `ports/board.h`, `platformio.ini`,
`tools/run_pipeline.sh`, plan 20 §5 ownership rows; IDF v6.0.2 `tools/cmake/{project,component,build}.cmake`,
`esp_driver_uart/include/driver/uart.h`; LVGL 9.2.2 from the spike's `managed_components/lvgl__lvgl`;
the S3 Arduino libs `sdkconfig`. No build was run.

Counts: critical 0, major 2, minor 11.

---

## F1 (major) The composition-root twin needs the Arduino header; D3/I7 contradict it and D.8 cannot see it

```
severity: major
where:    plan §4 D3, §6.5, I7, D.8, cut C-CAP (§7.4); src/main.cpp:21,49,209,319; lib/ckp_capture/EdgePulseCapture.h:3
scenario: §6.5 says idf/main/app_main.cpp is the twin of src/main.cpp with "same objects". src/main.cpp
          holds `static EdgePulseCapture capRX` (:49), calls capRX.begin (:209) and capRX.fetch (:319),
          and includes EdgePulseCapture.h (:21). That header includes <Arduino.h> (:3) and uses
          ARDUINO_ISR_ATTR. The twin in component `main` then needs the compat include dir, but D3 says
          "Only the sg_app wrapper sees the header" and I7 says new code never includes it. Either the
          build fails at B6 or the compat dir is quietly exposed to `main`. D.8 greps only direct
          `#include <Arduino.h>` lines (angle form only), so a transitive include from app_main passes
          D.8 = 0. Cut C-CAP stubs only CaptureRecorder.h (capture_none.cpp), not EdgePulseCapture, so
          the cut does not make the image link if app_main keeps capRX.
evidence: grep of src/main.cpp and EdgePulseCapture.h (verified). Build outcome not run.
fix:      state in §6.5 whether app_main keeps capRX; if it does, list the `main` component as a
          compat consumer with its own tags, extend D.8 to transitive includes (e.g. `-H` or
          compile_commands include-dir check for arduino_compat outside sg_app), and give C-CAP an
          EdgePulseCapture stub.
```

## F2 (major) Row P.2 cannot produce PARTIAL: build_board.sh finds ESP-IDF by a fixed path

```
severity: major
where:    plan §6.2 "Build:" paragraph; §8.3 P.2 (second half); D16
scenario: §6.2: build_board.sh "sources ~/esp/esp-idf-v6.0.2/export.sh when idf.py is not on the path".
          P.2 hides ESP-IDF "with PATH and IDF_PATH" only. On this machine export.sh is still at the
          fixed home path, so the script re-exports, builds and prints PASS; loop D reports PASS, not
          PARTIAL exit 4. The PARTIAL branch is never exercised by the gate meant to prove it, and an
          agent seeing P.2 fail is invited to change the script or the test.
evidence: plan text; `git -C ~/esp/esp-idf-v6.0.2 describe` = v6.0.2 per §18 V1 (the path exists).
          Not run (build_board.sh does not exist yet).
fix:      give build_board.sh an override for the IDF location (e.g. SG_IDF_DIR, default the home path)
          and have P.2 point it at an empty directory; state that in P.2.
```

## F3 (minor) NOT-RUN trigger of an IDF board is undefined, so PARTIAL can absorb real failures

```
severity: minor
where:    §6.2 exit codes; D16; §6.6
scenario: only "toolchain missing" is named as NOT-RUN. A failed component-manager resolution (no
          registry access, or a pinned version that is not on the registry), a broken python env in
          export.sh, or a missing `riscv32-esp-elf` are not classified. If build_board.sh maps them to
          NOT-RUN, a broken pin in idf_component.yml gives LOOP D PARTIAL instead of FAIL.
evidence: plan text; tools/run_pipeline.sh:725-735 (PARTIAL ranks below NOT-RUN and FAIL). plausible.
fix:      list the exact NOT-RUN conditions (idf.py/export.sh absent) and make every other failure FAIL.
```

## F4 (minor) Serial buffering semantics change hidden behind the compat `Serial`

```
severity: minor
where:    §6.4 console_uart, arduino_compat rows; D13
scenario: console_uart installs the driver with tx_buffer_size 0. IDF uart.h:106 and :540: with 0 the
          TX call "will block task until all data have been sent out, or at least pushed into TX FIFO".
          The S3's Serial is HWCDC (platformio.ini: ARDUINO_USB_CDC_ON_BOOT=1, ARDUINO_USB_MODE=1),
          which copies into a ring buffer and drains at USB speed. On the P4 every Serial.write from
          AppHost.cpp:75 (main task = UI apply + CLI) blocks about 11 us per byte at 921,600: a 2 KB
          LIST or NDJSON reply stalls the UI task about 22 ms; manager-task log lines (ConsoleLog)
          block that task too. No row measures it. Serial.flush (lv_pool_alloc.cpp:48, before abort)
          is listed but its meaning (wait for TX done vs no-op) is not specified.
evidence: uart.h text read (verified); timing effect plausible, not measured.
fix:      state the TX buffer size and the flush semantics (uart_wait_tx_done) in §6.4, and add the
          longest reply's blocking time to a bench row.
```

## F5 (minor) The compat contract leaves Arduino types and transitive includes open

```
severity: minor
where:    §4 D3, §6.4 arduino_compat row, D.8
scenario: (a) Arduino-ESP32 declares `unsigned long millis()/micros()` (32-bit, wraps). §6.4 says only
          "from esp_timer_get_time"; EspClock states "low 32 bits", the compat row does not. A 64-bit
          return compiles without a warning and changes wrap behaviour, e.g.
          CaptureRecorder.cpp:93-94 (`deadline = millis() + 500; while (... millis() < deadline)`).
          (b) The capture files use IRAM_ATTR (CaptureRecorder.cpp:47) and portENTER_CRITICAL (:65), and
          rely on Arduino.h for <stdint.h> types; whatever the compat Arduino.h includes to satisfy
          them is not one of the 9/19 tagged names, so the "closed list" counted by D.8 is not the
          whole surface. F2's probe used a scratch header whose includes are not recorded.
evidence: grep of the capture files (verified); Arduino signature from memory of the core, not
          re-read in vendored source (plausible).
fix:      write the exact signatures (unsigned long, truncation) and the header's own #include lines
          into §6.4 and count includes in D.8.
```

## F6 (minor) LVGL's pool hook needs the repository `include/` on the managed lvgl target

```
severity: minor
where:    §4 D5, §6.2 idf/CMakeLists.txt, §12a item 6
scenario: with BOARD_HAS_PSRAM, include/lv_conf.h:65-67 sets LV_MEM_POOL_INCLUDE "lv_pool_alloc.h";
          lv_mem_core_builtin.c:20-21 does `#include LV_MEM_POOL_INCLUDE`. The lvgl component's
          INCLUDE_DIRS are its own directories only (env_support/cmake/esp.cmake). §6.2 lists
          project-wide definitions but no project-wide include directory, and 12a item 6 allows extra
          include dirs only "in a wrapper". First B2 build fails "lv_pool_alloc.h: No such file".
          (The S3 gets it from `-I${PROJECT_DIR}/include` in platformio.ini build_flags.)
evidence: files read (verified); IDF supports the INCLUDE_DIRECTORIES build property
          (tools/cmake/component.cmake:470). Not built.
fix:      add the project-wide include of `<repo>/include` to the §6.2 list.
```

## F7 (minor) Component names come from directory names: `platform/esp` is component `esp`

```
severity: minor
where:    §6.2 ("platform/esp/  component sg_platform_esp"), §12a item 2
scenario: IDF v6.0.2 names a component by its directory basename (component.cmake:152-160,
          `set(component_name ${base_dir})`). `platform/esp` registers as `esp`, the board as
          `waveshare_p4_10in`. A `REQUIRES sg_platform_esp` in sg_app or main fails at configure.
          Listing `components` in EXTRA_COMPONENT_DIRS also duplicates the automatic scan
          (project.cmake:513); that only overrides silently.
evidence: IDF cmake source read (verified).
fix:      name the component by its real name (or the directory `platform/esp/sg_platform_esp`),
          and drop `components` from EXTRA_COMPONENT_DIRS.
```

## F8 (minor) Board facts defined in the board-independent project file

```
severity: minor
where:    §4 D1, §6.2 idf/CMakeLists.txt; D.7b
scenario: D1 makes idf/ "one project for every IDF board", yet idf/CMakeLists.txt defines
          BOARD_HAS_PSRAM and SIGGEN_USE_LITTLEFS=1 for every board, while SPIRAM=y and the
          partition table are in the board's files. A second IDF board without PSRAM or without a
          `spiffs` partition silently gets the PSRAM pool path and a failing mount. D.7b's
          `grep -v BOARD_HAS_PSRAM` exempts every line that mentions it; there is none today in
          core/ or lib/ui_lvgl (grep empty), so the exemption only covers new code, including a
          combined `#if BOARD_HAS_PSRAM && ...` chip test.
evidence: plan text; grep of src lib core include boards ports (verified).
fix:      move both definitions into the board component (public compile definitions) and drop the
          D.7b exemption.
```

## F9 (minor) D.7 and D.7b miss common forms

```
severity: minor
where:    §8.2 D.7, D.7b
scenario: D.7 matches only `GPIO_NUM_<n>` and `<..._pin|io_num|_gpio> = <n>`; `gpio_get_level(28)` in
          bench.cpp or `uart_set_pin(UART_NUM_0, 37, 38, ...)` in console_uart.cpp pass with 0. D.7b
          misses `#if SOC_...`, `CONFIG_SOC_...`, `__riscv`, `__XTENSA__`. M3 only tests the GPIO_NUM form.
evidence: regexes read; not executed against samples (plausible).
fix:      widen both regexes and add a mutation with a bare pin number.
```

## F10 (minor) "S3 unchanged" is checked by size and address, not bytes

```
severity: minor
where:    R6, I2, §8.1 S.3-S.5
scenario: S.3 compares image/RAM/flash sizes, S.4 onAlarm address and size, S.5 symbol sizes. A change
          of equal size (e.g. a different instruction in onAlarm, a changed constant) passes all
          three. S.1 (no file edited) is the actual guard; the "byte-identical ISR" claim is not tested.
evidence: plan text (verified).
fix:      compare `objdump -d` of onAlarm and the bytes of .iram0.text between the two ELF files.
```

## F11 (minor) Merge rule 12b item 3 conflicts with D.8's fixed counts and with cycle-20 ownership

```
severity: minor
where:    §12b items 1, 3; D.8; plan 20 ownership rows FW2 (line 1554), FW3 (line 1555)
scenario: FW3 adds lib/link_fw/player_table.{h,cpp}; §6.2 compiles lib/link_fw/*.cpp, so it enters the
          P4 build automatically. FW2 edits src/app_bus.cpp, FW3 src/exec_ports_esp.cpp, both compiled
          for the P4. If cycle 21 merges first, a FW2/FW3 change that needs a new compat name is "fixed
          under D3's rule", but D.8 expects exactly 9 (19), so that fix fails D.8; and the cycle-20
          platform-esp task has no territory in idf/ or platform/esp to make it (AGENTS.md §1).
evidence: plan 20 lines read (verified); outcome of the merge plausible.
fix:      state who owns P4 fixes during cycle 20's remaining gates and make D.8 count tags against a
          listed table rather than a literal.
```

## F12 (minor) Gate order: B3's complete image links code that arrives at B5 and B6

```
severity: minor
where:    §7.1 B3, B5, B6; §7.2 B2/B3 exits D.1, D.11
scenario: exec_ports_esp.cpp (in sg_app) references PatternStorage::loadDsl/listPatternsBounded/
          saveDslSafe (:58, :65, :67), captureFetchPattern/captureStart/captureLoopback* (:51, :76-80) and
          ui_update_saved (:72). App_main complete at B3 binds these tables, so D.1 needs the B5 twin
          and the B6 capture files or the cut stubs. Using the stubs before a cut is decided makes D.11
          list them as "cut stubs in use" while no cut has been recorded.
evidence: grep of exec_ports_esp.cpp (verified); link outcome plausible.
fix:      allow the two stubs as temporary B3/B4 files in §7, with D.11 expectations per gate.
```

## F13 (minor) Bench hook and task-name knowledge in board-independent idf/main

```
severity: minor
where:    §6.5 bench.cpp, bench_board.cpp; A8
scenario: bench_board.cpp must run p4RotationSet "20 s after start", but nothing says what starts it.
          If app_main or bench.cpp calls it, idf/main includes a board-private header (forbidden by
          §6.5). bench.cpp's `stk_lvgl` uses xTaskGetHandle("taskLVGL"), the esp_lvgl_port task name,
          in board-independent code; on a board without that task the handle is null.
evidence: plan text; plausible.
fix:      state the start path for bench_board.cpp (e.g. from uiRuntimeStart under CONFIG_SG_BENCH)
          and have the board report the graphics-task stack mark.
```

## F14 (minor, plausible) LittleFS configuration differs silently from the S3's

```
severity: minor
where:    §6.2 sdkconfig.defaults; D14; B4
scenario: the S3 Arduino libs are built with CONFIG_LITTLEFS_OBJ_NAME_LEN=64, CACHE_SIZE=512,
          READ/WRITE_SIZE=128, LOOKAHEAD 128, USE_MTIME=y, MALLOC_STRATEGY_DEFAULT
          (framework-arduinoespressif32-libs/esp32s3/sdkconfig:4493-4519). The P4 defaults list no
          LITTLEFS_* key, so it gets joltwallet/littlefs 1.23.4's defaults, not checked. "Same storage
          code" may then see different name limits, cache RAM and probe results.
evidence: S3 values read (verified); 1.23.4 defaults not read (unverified).
fix:      pin the LITTLEFS_* keys to the S3 values in sdkconfig.defaults, or record the differences.
```

---

## Checked, no defect found

- No board, chip or framework `#if` in `core/`, `lib/ui_lvgl`, `lib/ui_model` (grep empty).
- `LV_USE_QRCODE` is 1 in both `include/lv_conf.h:810` and the simulator, so D.10's allow-list does not
  contradict D5. `LV_USE_FS_ARDUINO_ESP_LITTLEFS` is 0.
- `LV_CONF_PATH` takes precedence over LVGL's own `LV_CONF_INCLUDE_SIMPLE` (lv_conf_internal.h:50-57).
- `sim/lvgl/CMakeLists.txt` excludes `serial_cli.cpp` (F4 of the plan holds).
- `core/` purity is covered by `test/check_core_purity.py` (C.1); note that IDF gives every component
  the common requirements (build.cmake:327-329), so D.9 alone does not prove I4.

## Not verified

No IDF build, no loop run, no run of the D.7/D.7b regexes on samples, joltwallet/littlefs 1.23.4
defaults, HWCDC buffering in the vendored Arduino core source.
