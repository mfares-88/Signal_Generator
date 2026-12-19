# Gate V2 refute, lens board-independence + correctness of the bench entry points (bodies)

Worktree: /home/mfares/0.Projects/00.Signal_Generator-c21P4, HEAD 0a7ec32. Read-only; no builds.
Files read in full: boards/waveshare_p4_10in/p4_hw.c, bench_board.cpp; idf/main/bench.cpp, bench.h;
platform/esp/sg_platform/serial_cli_uart.cpp; idf/tools/srcset.sh, p4_port.sh; tools/capture/pico_capture.py
and the CP1 test (test_edge_checks.py, test_pico_channels). Context read: p4_pins.h, p4_rotation.h,
p4_bench.h, display_waveshare_p4_10in.cpp (rotation setter, bench start), board_waveshare_p4_10in.cpp,
ports/board.h, ports/AppBus.h, src/app_bus.cpp readActiveTable, core/app_core/Dispatch.{h,cpp} (SerialIo,
waitBytes), console_uart.{h,cpp}, spikes/idf_p4_waveshare10/main/main.c (the "moved unchanged" source),
plan 21 sections 6.5, D.11, B-P4.3/8/10.

## Result: 0 critical, 0 major, 3 minor

## Commands run and results
- `python3 -I tools/capture/test_edge_checks.py` -> `76 checks, 0 failure(s)` (includes test_pico_channels).
- `python3 -I tools/capture/test_measure_period.py` -> `89 checks, 0 failure(s)`.
- `bash idf/tools/srcset.sh idf/build/waveshare_p4_10in` (and `-bench`, `-fault`; existing build dirs, script
  only reads compile_commands.json) -> each `SRCSET s3=73 missing=9 expected=9 unexpected=0 extra_missing=0
  stubs=-`, rc=0; the nine missing names equal the plan list.
- `bash idf/tools/p4_port.sh` (real sysfs) -> `/dev/ttyACM1`, rc=0. Fake sysfs trees (scratch dir, removed):
  one matching tty -> path, rc=0; two ttys on 1a86:55d3 -> rc=2 with message.
- Scratch: pico_capture.write_csv(C,D) output read by `measure_period.py --channel C` and `--channel D` ->
  both VERDICT MEASURED (the header "Channel C" is matched by the last-word rule).
- grep for `#if/#ifdef` naming ESP32/CONFIG_/board/chip in core/, lib/ui_lvgl, lib/ui_model -> none.
  grep for GPIO numbers / gpio_num_t in idf/main, platform/esp (outside compat.cpp, which is the
  Arduino-compat shim) -> none; `idf/main/CMakeLists.txt` and `app_main.cpp` hold no pin number.

## Board-independence verdict
- p4_hw.c: every GPIO and panel/touch value comes from p4_pins.h (board dir); no number in the body.
  Compared line by line with the spike functions (backlight_start/on, lcd_start, touch_start,
  touch_read_cb): identical calls, values and order. The only differences are the p4_ prefix,
  DPI_FBS=1 (named in the header comment), `s_touch` file-static, and a NULL guard in the read callback
  (touch absent -> released instead of a NULL dereference). APIs exist in IDF 6.0.2 on disk
  (esp_lcd_new_panel_io_i2c takes i2c_master_bus_handle_t, esp_lcd_dpi_panel_enable_dma2d at
  esp_lcd_mipi_dsi.h:278).
- bench.cpp (idf/main): pins only through `board::signalPins()`; `-1` pins skipped; no board name, no
  chip `#ifdef`. `#if CONFIG_SG_BENCH` is a build-variant switch, not a board/chip one. Uses
  `esp_*` and `gpio_*` APIs, which is allowed outside core/.
- bench_board.cpp: board dir; the only `#if` is the CMake `CONFIG_SG_BENCH` source selection; sdkconfig.h
  is included in display_waveshare_p4_10in.cpp so `#if CONFIG_SG_BENCH` at the p4BenchStart call is live.
- serial_cli_uart.cpp: same SerialIo table shape as lib/ui_lvgl/serial_cli.cpp (field order matches
  core/app_core/Dispatch.h:38-46). No board knowledge. FREERTOS_HZ=1000 (idf/sdkconfig.defaults:6) so
  `pdMS_TO_TICKS(1)` = 1 and the 1 ms `waitBytes` sleep does not degrade to `vTaskDelay(0)`.
- Entry-point checks that came out clean: bench line formats equal plan 6.5 and the bench_cycle.py LIVE
  regex; readActiveTable(cap 0) returns valid info without copying (app_bus.cpp:378-396), so `slots` is
  right; the rotation flip direction matches B-P4.8 (default 90 -> 270 first); esp_intr_dump,
  xTaskGetHandle (INCLUDE_xTaskGetHandle 1), uxTaskGetStackHighWaterMark exist as cited.

## Findings

### F1 minor - srcset.sh stub labels are fixed text, plan D.11 asks for "awaiting <gate>" before B4
where: idf/tools/srcset.sh:95-98 (STUBS array), plan 21 D.11 (line 576) and section 6.2 (line 361: "capture_none.cpp is in the build from gate B3 until gate B4")
scenario: a P4 build that still compiles `capture_none.cpp` (the pre-B4 state) prints `capture_none.cpp:cut C-CAP`,
i.e. it reports the temporary stub as a taken cut. The "awaiting <gate>" form of the plan is never printed. A reader
or a script that treats "cut C-CAP" as a recorded cut would accept a build that is only waiting for B4.
evidence: read; current builds print `stubs=-` (capture_none.cpp is not compiled; fs_none.cpp does not exist), so
the label is not reached today. Not reachable at the present gate; the label would be wrong only if the stub came back.

### F2 minor - tools/capture/README.md was not updated for `block --channels`
where: tools/capture/README.md:41-47 (block section: usage line, "`.npz` holds `dt`, `A`, `B`", "`.csv` has the header `Time,Channel A,Channel B`")
scenario: README documents only `[--duration-ms] [--timebase]`; with `--channels C,D` the npz keys are `C`,`D` and the
CSV header is `Channel C`/`Channel D`. A later session following the README for the H-P4.1 captures does not learn the
option, nor that the npz keys change. (The module docstring and `--help` do document it; the CSV is readable by
measure_period.py, verified above; stream stays A,B.)
evidence: read README against pico_capture.py:14-15, 338-339. Documentation gap only.

### F3 minor (plausible) - the capture-input read-back cannot tell "jumper fitted" from "pin floats and happens to follow"
where: idf/main/bench.cpp:131-140 (capture_in configured input, no pull), :171-185; plan B-P4.3 / K17
scenario: B-P4.3 treats `cap_lo=0 cap_hi=1` on the ckp line as proof that the GPIO28-GPIO31 jumper is on the right
pins. With the jumper absent the input floats (plan 6.5 says the values "mean nothing"); a pin that settles low then
reads high through coupling from the driven neighbour GPIO28 would still print 0/1. The row therefore cannot reliably
detect a missing jumper; B-P4.L1 (which needs the jumper) would then fail later instead of here.
evidence: read only; not reproducible without the board (hardware-deferred). Probability low; the gate stays safe
in the failing direction for the timing rows (they do not use the jumper).

## Not findings (checked, clean)
- CP1: default A,B path unchanged (setup_channels default, write_csv default, stream untouched; test pins the default CSV bytes and `--help`). parse_channels rejects "", "A,,B", "A;B", "1", duplicates, unknown letters with exit 2 before the scope is opened. Over-range flag bits map per channel (bit 2/3 for C/D). Trigger-off call names channel A even when A is not enabled; enable=0, status ignored, no effect.
- CP1 plausible/untestable here: timebase validity for the 4425A depends on how many channels are enabled; C,D is two channels like A,B, and a wrong timebase would fail loudly in `GetTimebase2` (`chk`), not silently. Hardware-deferred.
- bench task stack 4,096 B across NVS commit in `p4RotationSet` at 20 s: stk_bench is printed every 10 s afterwards, so B-P4.10 covers it. Hardware-deferred, no defect shown.
- p4_port.sh: `/dev/<tty>` is derived from the sysfs name and is not checked for existence; plan 6.2 does not ask for it.
