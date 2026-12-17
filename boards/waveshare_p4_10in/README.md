# Board: Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 (`waveshare_p4_10in`)

ESP32-P4 chip rev v1.3 (revision group below v3.0), 32 MB NOR flash, 32 MB in-package PSRAM,
JD9365 MIPI-DSI panel 800x1280 (run as 1280x800 landscape), GT9271 touch (GT911 driver),
ESP32-C6 companion (not used in this slice). Built with ESP-IDF v6.0.2: `bash idf/build_board.sh waveshare_p4_10in`.
Plan: `_1.Plans/21.P4-IDF-Port_plan.md` (cycle 21).

## Files

| File | Content |
|---|---|
| `board_waveshare_p4_10in.cpp` | `caps()`, `signalPins()`, `outputPinRefusal()`; plain C++ (native test `test_board_waveshare_p4_10in`) |
| `display_waveshare_p4_10in.cpp` | the UI runtime group of `ports/board.h` (plan 21 §6.3): esp_lvgl_port 2.7.2, start hold, pre-flight, port check, rotation from NVS `board/rot` |
| `p4_hw.c`, `p4_hw.h` | backlight, panel and touch bring-up and the touch read callback, moved from the cycle-19 spike (C: the JD9365 table uses compound literals) |
| `p4_pins.h`, `jd9365_init.h` | display/touch pins and panel start-up table, the spike's files with only the header comment changed |
| `p4_rotation.h` | board-private `p4RotationSet` / `p4RotationGet` (used only by the bench task) |
| `bench_board.cpp`, `p4_bench.h` | bench image only (`CONFIG_SG_BENCH`): task `sgbench` (core 0, prio 1, 4 KiB): stack lines every 10 s, rotation flip at 20 s (row B-P4.8) |
| `flash.conf` | flash facts for `idf/flash_board.sh`: chip, chip id 18, revision range 100..199, offsets, bootloader limit, first-flash erase ranges, backup file |
| `lv_conf_board.h` | LVGL configuration: `include/lv_conf.h` with `BOARD_HAS_PSRAM`, `LV_USE_OS LV_OS_NONE`, `LV_BUILD_EXAMPLES 0` |
| `Kconfig`, `sdkconfig.defaults.board`, `partitions.csv`, `idf_component.yml` | board options, IDF settings, flash layout (D14), pinned display components |

## Signal pins (GPIO number = the chip's; header pin = position on the 40-pin header)

| Role | GPIO | Header pin | Role | GPIO | Header pin |
|---|---|---|---|---|---|
| Hall CKP out | GPIO28 | 26 | VR CKP + (not driven) | GPIO49 | 10 |
| Hall CMP1 out | GPIO29 | 22 | VR CKP - (not driven) | GPIO50 | 8 |
| Hall CMP2 out | GPIO30 | 20 | VR CMP + (not driven) | GPIO51 | 6 |
| Capture in | GPIO31 | 18 | VR CMP - (not driven) | GPIO52 | 4 |
| ISR debug (not driven) | GPIO32 | 9 | Ground | - | 21, 27 |

Header pin 31 is RXD (GPIO38) and header pin 33 is TXD (GPIO37): the console UART0, through the
board's CH343 USB-UART bridge (USB `1a86:55d3`, found by `idf/tools/p4_port.sh`), 921,600 baud.
Source: `_1.Plans/ref/waveshare-p4-10.1-header.md` (the user's header drawing, confirmed
2026-12-17). The bench jumper is fitted between GPIO28 (header pin 26) and GPIO31 (header pin 18).

Every other GPIO 0..54 is refused as a signal output, with its reason (plan 21 §6.3; master plan
§4.4, schematic PCB Rev1.3): display 23, 26, 27, 33; touch I2C 7, 8; ESP32-C6 link 6, 14-19, 54;
audio 9-13, 53; SD card 39-45; 32 kHz crystal 0, 1; battery sense 20; USB 24, 25; strapping or
console 34-38; spare header pins 2-5, 21, 22, 46-48.

## Display, touch, backlight (from `p4_pins.h`; provenance lines there)

- Panel JD9365, 2 DSI lanes at 1,500 Mbps, D-PHY LDO channel 3 at 2,500 mV, RGB565, reset GPIO27
  (active low); init table of the Waveshare BSP 2.0.4 (`jd9365_init.h`).
- Backlight GPIO26, LEDC low-speed timer 1 channel 1, 10 bit, 5 kHz, active high.
- Touch GT9271 on I2C port 1, SDA GPIO7, SCL GPIO8, 400 kHz, address 0x5D (else 0x14); reset and
  interrupt not connected.
- LVGL: partial mode, software rotation 90 (default) or 270 from NVS `board/rot`, three internal DMA
  buffers of 81,920 B (32 lines), task `taskLVGL` core 0 priority 1 stack 16,384 B. Every display,
  DMA2D and touch interrupt is created on core 0 (the pulse engine has core 1).

## Verified on hardware

| What | Status |
|---|---|
| Spike image (same panel/touch/backlight values): colours, landscape 90 with TL marker top left, touch at TL and BR, no tearing | PASSED by the user, gate U, 2026-12-17 |
| This board component's image (rows U21.1-U21.3, B-P4.*) | NOT YET RUN (hardware-deferred until gate F) |
| Signal outputs, timing, interrupt placement | NOT YET RUN (B-P4.*, H-P4.*) |

When the user has passed rows U21.1-U21.3, this directory becomes a locked area (AGENTS.md §4).
