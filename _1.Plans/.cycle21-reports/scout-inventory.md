# Cycle 21 scout inventory: S3 Arduino firmware to ESP-IDF v6.0.2 (P4 10.1")

Method: `graphify` is not installed (pip blocked by PEP 668), so this is grep-based. Every
include below was read from source. Paths are relative to the worktree root
`/home/mfares/0.Projects/00.Signal_Generator-c21P4/`.

Portability key: **AS-IS** = plain ESP-IDF, no change. **SMALL** = IDF-native or POSIX with a
small swap. **ARDUINO** = Arduino/WiFi API bound, needs rewrite or a new board/adapter file.

## 1. Compiled units (platformio.ini:20-27, lib/* auto-linked by PIO)

Build filter (`platformio.ini:44`): `src/`, `core/app_core`, `core/sig_model`, `core/sig_codec`,
`core/sig_compile`, `core/rec_store`, `core/link_proto`, `core/link_ws`, `core/app_profile`,
`boards/jc4827w543`. `lib/*` is compiled by PIO's LDF. `adapters/wasm` is not built into firmware.

| Unit | Framework includes (file:line) | Verdict |
|---|---|---|
| core/app_core, sig_model, sig_codec, sig_compile, sig_edit, rec_store, link_proto, link_ws, app_profile | none outside std and own headers (grep of core/) | AS-IS |
| ports/*.h | std only (`ports/IClock.h:3`, `ports/board.h:4-5`, `ports/IPackFile.h:5-6`) | AS-IS |
| include/lv_conf.h, lv_pool_alloc.h | LVGL config (`LV_CONF_INCLUDE_SIMPLE` in platformio.ini:36) | SMALL: move to sdkconfig `CONFIG_LV_*` (spike already does) |
| src/main.cpp | `Arduino.h:13`, `freertos/FreeRTOS.h:16`, `portmacro.h:17`, `task.h:18`; `Serial.begin`, `delay`, `xTaskCreatePinnedToCore` | ARDUINO (entry point, rewrite as `app_main`) |
| src/app_bus.cpp | `freertos/queue.h:29`, `semphr.h:30`, `task.h:31` | AS-IS (FreeRTOS API is native IDF) |
| src/exec_ports_esp.cpp | `Arduino.h:8`, `freertos/task.h:12`; `micros()` | SMALL (`esp_timer_get_time`) |
| src/lv_pool_alloc.cpp | `Arduino.h:17`, `esp_heap_caps.h:20`; `Serial.printf` | SMALL |
| boards/jc4827w543/* | `Arduino.h:25`, `Wire.h:26`, `esp_heap_caps.h:27`, `Arduino_GFX_Library.h:28`, `TAMC_GT911.h:30` (`display_jc4827w543.cpp`) | ARDUINO (S3 only; stays) |
| boards/host_sim/* | `lvgl.h:4` only | AS-IS |
| lib/app_host/AppHost.cpp | `Arduino.h:4` | SMALL |
| lib/app_exec, lib/dsl, lib/patterns, lib/sweep (logic) | no framework includes in the grep, except Sweep below | AS-IS |
| lib/sweep/Sweep.cpp | `Arduino.h:21` (debug Serial), `freertos/task.h:24`, `semphr.h:25`, `esp_timer.h:28` | SMALL |
| lib/ckp_gen (generator) | `esp_attr.h`, `esp_err.h`, `driver/dedic_gpio.h:17`, `driver/gpio.h:18`, `driver/gptimer.h:19`, `esp_intr_alloc.h:21`, `esp_private/gptimer.h:22`; `freertos/semphr.h` in .h:100 | AS-IS (already native IDF) |
| lib/ckp_gen/GenLog.cpp | stdio only | AS-IS |
| lib/ckp_capture | `Arduino.h` (`EdgePulseCapture.h:3`, `CaptureRecorder.cpp:22`), `esp_heap_caps.h:23`, `freertos/*`, `soc/gpio_reg.h:6`; `attachInterrupt` (`EdgePulseCapture.cpp:30`, `CaptureRecorder.cpp:78`) | SMALL (`gpio_isr_handler_add`) |
| lib/clock_arduino/ArduinoClock.h | `Arduino.h:8` | SMALL (esp_timer_get_time) |
| lib/log_serial/SerialLog.h | `Arduino.h:7` (ILog over Serial) | SMALL (`uart_write_bytes` / `putchar`) |
| lib/storage/NvsStore.cpp | `nvs.h:19`, `nvs_flash.h:20` (native IDF) but `Preferences` mentioned in the same unit | AS-IS for NVS calls |
| lib/storage/LittleFSInit.cpp | `Arduino.h:27`, `LittleFS.h:28`; `LittleFS.begin/open/total/used` | SMALL (`esp_vfs_littlefs_register`) |
| lib/storage/PatternStorage.cpp | `Arduino.h:17`, `LittleFS.h:18`, `esp_heap_caps.h:20` | SMALL |
| lib/link_fw/pack_file_lfs.cpp | POSIX only (`errno.h`, `fcntl.h`, `sys/stat.h`, `unistd.h`); VFS registration per header comment | AS-IS (POSIX VFS) |
| lib/link_fw/store_fw.cpp | `esp_heap_caps.h:15`, `esp_timer.h:16`; `LittleFS.h:20` used for `mountpoint/total/used` (`store_fw.cpp:84-87`) | SMALL |
| lib/wifi_link/wifi_link.cpp | `Arduino.h:49`, `WiFi.h:51`, `esp_event.h:52`, `esp_mac.h:54`, `esp_random.h:55`, `esp_wifi.h:56`, `freertos/FreeRTOS.h:58`; ESPmDNS; `xTaskCreatePinnedToCore`; ~25 `millis()` | ARDUINO (rewrite on `esp_wifi`/`esp_netif`/`mdns` component) |
| lib/wifi_link/wifi_creds.cpp | `Preferences.h:13` (11 uses) | ARDUINO (move to NVS) |
| lib/ui_lvgl (screens, widgets, shell, picker, keypad, Registry) | `lvgl.h` via `ui_internal.h:4`, `screens_base/screens_base.cpp:6` | AS-IS for LVGL |
| lib/ui_lvgl/serial_cli.cpp | `Arduino.h:4`; `Serial.read/peek/available`, `millis`, `delay` | ARDUINO (replace with UART driver) |
| lib/ui_model | no framework includes | AS-IS |

## 2. Port interfaces and board implementations

| Port | File | S3 implementation | Location |
|---|---|---|---|
| board contract (`BoardCaps`, `SignalPins`, `caps()`, `signalPins()`, `outputPinRefusal`, `uiRuntimeStart/Pump/Lock/Unlock`, `touchFineMoves`, `pixelAlloc/pixelFree`) | `ports/board.h:9-47` | `boards/jc4827w543/board_jc4827w543.cpp` (caps 480x272, diag 109 mm, `:31-37`) and `boards/jc4827w543/display_jc4827w543.cpp` (display, GT911, backlight) | boards/jc4827w543/ |
| `BoardCaps` struct | `ports/board.h:9-16` (name, outputs, inputs, width, height, diag_mm) | jc4827w543 `kCaps` | `board_jc4827w543.cpp:31` |
| `IClock` (nowMs, nowUs) | `ports/IClock.h:7-9` | `ArduinoClock` | `lib/clock_arduino/ArduinoClock.h:8` |
| `ILog` (write) | `ports/ILog.h:8-9` | `SerialLog` | `lib/log_serial/SerialLog.h:7` |
| `INetControl` (request, task-level) | `ports/INetControl.h:9` | wifi_link (`lib/wifi_link/wifi_link.cpp`) | lib/wifi_link/ |
| `IPulseEngine` (apply, setRpm, start, stop, invert, healthPoll, edgeCounter, cycle timing) | `ports/IPulseEngine.h:11-25` | `TableCkpGenerator` via `lib/ckp_gen/PulseEngineAdapter.h` | lib/ckp_gen/ |
| `IRecordStore` (put, get, del, list, compact, stats) | `ports/IRecordStore.h:19-25` | `core/rec_store/PackStore` over `IPackFile` | core/rec_store/PackStore.h |
| `IPackFile` (size, readAt, append, sync, truncate, commitTemp, removeTemp) | `ports/IPackFile.h:9-16` | `lib/link_fw/pack_file_lfs.cpp` (POSIX on LittleFS) | lib/link_fw/ |
| `AppBus` | `ports/AppBus.h` | `src/app_bus.cpp` | src/ |
| Exec ports | `src/exec_ports_esp.h/.cpp` | ESP exec bindings (`micros()`) | src/ |
| Host (sim) board | `boards/host_sim/host_sim.h` | `boards/host_sim/board_host_sim.cpp` | boards/host_sim/ |

Note: `board.h` says the board file is chosen at build time with no macro in `core/` or UI
(AGENTS.md section 2). A P4 board file would be a new `boards/waveshare-p4-10/` with the same
functions. Its caps must give 1280x800 (or 800x1280 with rotation) and diag >= 170 mm to be
`UiClass::Expanded` (see section 4).

## 3. Pulse-engine ISR path

| Piece | File:line | Framework APIs |
|---|---|---|
| Table generator (alarm ISR) | `lib/ckp_gen/TableCkpGenerator.h:173-174` (`static bool IRAM_ATTR onAlarm`) | `gptimer_handle_t`, `gptimer_alarm_event_data_t` |
| Timer setup | `lib/ckp_gen/TableCkpGenerator.cpp:208-250` | `gptimer_new_timer` (208), `gptimer_get_resolution` (221), `gptimer_register_event_callbacks` (232, `cbs.on_alarm`), `gptimer_set_alarm_action` (241), `gptimer_enable` (250) |
| Start/stop/reload | `TableCkpGenerator.cpp:336-373, 380-385, 462-463, 614-626` | `gptimer_set_raw_count`, `gptimer_start`, `gptimer_stop`, `gptimer_get_raw_count` (672-673) |
| Output bundle | `TableCkpGenerator.cpp:196-200, 385, 619` | `dedic_gpio_new_bundle`, `dedic_gpio_bundle_write`, `dedic_gpio_del_bundle` |
| Plain GPIO setup | `TableCkpGenerator.cpp:164-193` | `gpio_config`, `gpio_set_level`, `gpio_set_drive_capability` |
| ISR core check | `TableCkpGenerator.cpp:262-263` | `gptimer_get_intr_handle`, `esp_intr_get_cpu` |
| Edge capture (Arduino) | `lib/ckp_capture/EdgePulseCapture.cpp:30`, `CaptureRecorder.cpp:47,78` | `attachInterrupt`, `digitalPinToInterrupt`, `IRAM_ATTR onEdge` |
| Capture register read | `EdgePulseCapture.cpp:6` | `soc/gpio_reg.h` (chip-specific, check on P4) |

Port plan: the generator is already native IDF and is the easy part. Capture needs
`gpio_isr_handler_add` and `esp_intr_alloc` (or `gpio_install_isr_service`). Verify the
`esp_private/gptimer.h` symbol and the `soc/gpio_reg.h` register names against the IDF v6.0.2
headers on P4. The ISR rules in the `isr-rules` skill apply (no `vTaskDelay`, no logs, no
non-IRAM calls).

## 4. UI: layout class and resolution

| Item | Location |
|---|---|
| `enum class UiClass { Headless, Compact, Expanded }` | `core/app_core/UiPolicy.h:5` |
| Expanded threshold: width >= 1024, height >= 600, diag >= 170 mm | `core/app_core/UiPolicy.h:6-8` |
| `uiClassFor(width, height, diag)` | `core/app_core/UiPolicy.h:9` |
| Metrics tables (kExpanded, kCompact) and `metricsFor` | `lib/ui_model/Metrics.cpp:9, 23`; header `lib/ui_model/Metrics.h:1-23` |
| S3 board caps: 480x272, 109 mm, so Compact | `boards/jc4827w543/board_jc4827w543.cpp:31-37` |
| P4 spike panel: 800x1280 native, software rotation | `spikes/idf_p4_waveshare10/main/spike_pins.h:41-42`, `main.c:262` |

So the P4 UI gets Expanded (1280x800 landscape, diag 10.1" = 254 mm) from the board caps, with
no screen code change. The UI in `lib/ui_lvgl` and `lib/ui_model` uses only `lvgl.h` and
`Metrics`, so the screens compile without Arduino. The exception is `serial_cli.cpp` (section 1).

LVGL simulator: `sim/lvgl/CMakeLists.txt` builds LVGL 9.2.2 from `.pio/libdeps/esp32-s3-n4r8/lvgl`
(line 7; a PIO-dependent path, so it must be re-pointed for an IDF build), and globs
`lib/ui_lvgl/*.cpp` (line 19) with `-Wall -Wextra -Werror` (line 33). That glob includes
`serial_cli.cpp`, which includes `<Arduino.h>` (`serial_cli.cpp:4`). No Arduino shim was found
under `sim/` (grep). **Open question**: confirm how the sim excludes or shims `serial_cli.cpp`
before relying on the sim for the port. `sim/lvgl/lv_conf_sim.h` and `sim/lvgl/harness.h:4` use
lvgl only. `boards/host_sim` is the sim board (lvgl.h:4 only).

## 5. Cycle 19 P4 spike: `spikes/idf_p4_waveshare10/`

| Item | File / value |
|---|---|
| Files | `CMakeLists.txt`, `dependencies.lock`, `sdkconfig.defaults`, `main/{main.c, CMakeLists.txt, idf_component.yml, spike_pins.h, jd9365_init.h, Kconfig.projbuild}`; shared screen `spikes/common/spike_screen.c` (CMakeLists:7) |
| Build | `CMakeLists.txt`: `idf.py`, cmake 3.22, `REQUIRES esp_lcd esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_hw_support esp_timer esp_psram hal` |
| IDF | `idf` ==6.0.2 (`idf_component.yml`; lock line 69) |
| LVGL | `lvgl/lvgl` ==9.2.2 (lock line 76) |
| esp_lvgl_port | `espressif/esp_lvgl_port` ==2.7.2 (lock line 65). D12: 2.9.x does not compile on IDF 6.0.2 DSI, 2.8.x needs LVGL 9.2.2 `RGB565_SWAPPED` |
| LCD panel | `espressif/esp_lcd_jd9365` ==2.0.2 (lock line 27) |
| Touch | `espressif/esp_lcd_touch` ==1.2.1 (lock 37), `esp_lcd_touch_gt911` ==1.2.2 (lock 51) |
| Chip/revision | `sdkconfig.defaults`: ESP32P4, `CONFIG_ESP32P4_REV_MIN_100`, `CONFIG_ESP32P4_SELECTS_REV_LESS_V3` (chip v1.3, rev range 100-199) |
| Flash/PSRAM | 32 MB flash, single-app partitions, PSRAM hex 200 MHz (`sdkconfig.defaults`) |
| Console | UART0 (`CONFIG_ESP_CONSOLE_UART_DEFAULT`) |
| LVGL config | RGB565, Montserrat 14/28, pool 96 KiB (`CONFIG_LV_MEM_SIZE_KILOBYTES=96`) |
| Display bring-up | `main.c` `esp_lcd_new_panel_jd9365` with `JD9365_800_1280_PANEL_60HZ_DPI_CONFIG_CF` (`main.c:166`); DSI 2 lanes, 1500 Mbps (`spike_pins.h:43,45`); PHY LDO channel 3 at 2500 mV (`spike_pins.h:48-49`); `esp_ldo_acquire_channel`; RST on GPIO 27 (`spike_pins.h:27`) |
| Backlight | LEDC timer 1, channel 1, GPIO 26, 5 kHz, 10 bit, active high (`spike_pins.h:31-39`; `main.c:101-129`) |
| Touch | GT911 on I2C port 1, SDA 7, SCL 8, 400 kHz, addr 0x5D or 0x14 (`spike_pins.h:62-76`); no RST/INT pin (PIN_NONE, `:66-67`) |
| Rotation | software `lv_display_set_rotation` (`main.c:262`); `SPIKE_ROTATION` Kconfig |
| Revision and perf | `CONFIG_COMPILER_OPTIMIZATION_PERF=y` (gate P2); `CONFIG_FREERTOS_HZ=1000` |
| Memory note | `main.c:62-67`: RETENT_RAM largest free block 102,400 B; esp_lvgl_port 2.7.2 returned a freed context (see `lvgl_bufs_fit()`) |

Reusable as the P4 board layer: the display, touch and backlight code in `main.c` (lines
101-200 range) can be moved into the new board file, as `display_jc4827w543.cpp` was the S3 one.
Pins are board facts, so they belong only in the board file.

## 6. NVS, LittleFS pack store, WiFi, serial CLI: Arduino APIs used

| Subsystem | File | Arduino / framework APIs | Port |
|---|---|---|---|
| NVS settings | `lib/storage/NvsStore.cpp:19-20` (native `nvs.h`, `nvs_flash.h`); `nvs_open/set_u*/get_u*/set_str/commit/close/flash_init/erase` (lines 100-327) | none (already IDF) | AS-IS |
| NVS schema | `lib/storage/NvsSchema.h`, `NvsStore.h` | none | AS-IS |
| Wi-Fi creds | `lib/wifi_link/wifi_creds.cpp` (11x `Preferences`); `wifi_creds.h` | `Preferences` | ARDUINO: move to `nvs_*` |
| LittleFS pattern store | `lib/storage/LittleFSInit.cpp:9,60,67-68,80,96`; `lib/storage/PatternStorage.cpp:17-18` | `LittleFS.begin/total/used/open`, `Arduino.h`, `LittleFS.h` | SMALL: `esp_vfs_littlefs_register`, `esp_littlefs_info`, POSIX `fopen` |
| LittleFS pack store | `lib/link_fw/pack_file_lfs.cpp` (POSIX `open/read/write/fsync/rename`, `:7-14`); `lib/link_fw/store_fw.cpp:6,20,84-87` | `LittleFS.mountpoint/total/used`, `LittleFS.h`; `esp_timer_get_time` | pack file AS-IS; store_fw SMALL |
| WiFi driver | `lib/wifi_link/wifi_link.cpp:49-58, 25 millis(), 4 vTaskDelay, xTaskCreatePinnedToCore`; `WiFi.begin/scanNetworks/softAP/onEvent/localIP/RSSI/mode/persistent/setAutoReconnect`; `MDNS.begin/add/end` | ARDUINO: rewrite on `esp_wifi_*`, `esp_netif_*`, `esp_event_handler_instance_register`, `mdns` component; `esp_mac.h`, `esp_random.h` already native |
| Serial CLI | `lib/ui_lvgl/serial_cli.cpp:4` (`Serial.available/peek/read`, `millis`, `delay`); `lib/wifi_link/wifi_link.cpp` (Serial.printf logs, 17 uses); `src/main.cpp` (`Serial.begin`) | ARDUINO: replace with `uart_driver_*` or `usb_serial_jtag`, `esp_log`/`printf` |
| Log port | `lib/log_serial/SerialLog.h:7` | ARDUINO: IDF `printf`/`uart_write_bytes` |

## Summary

1. `core/` (app_core, sig_model, sig_codec, sig_compile, sig_edit, rec_store, link_proto, link_ws, app_profile), `ports/` and `lib/ui_model` are std-only and portable AS-IS.
2. The ISR pulse path (`lib/ckp_gen`, gptimer + dedic_gpio) is already native ESP-IDF and ports AS-IS; the Arduino edge capture (`lib/ckp_capture`) needs `gpio_isr_handler_add`.
3. Arduino-bound and needing rewrite: `lib/wifi_link` (WiFi/mDNS/Preferences), `lib/ui_lvgl/serial_cli.cpp`, `lib/log_serial`, `src/main.cpp`, `boards/jc4827w543` (S3 only).
4. Small swaps: LittleFS init and PatternStorage (`esp_vfs_littlefs`), `lib/clock_arduino`, `lib/sweep`, `lib/app_host`, `src/exec_ports_esp.cpp`, `src/lv_pool_alloc.cpp`, `include/lv_conf.h` to sdkconfig.
5. NVS (`lib/storage/NvsStore.cpp`) is already IDF; only the Wi-Fi credential store (`wifi_creds.cpp`) uses Preferences.
6. The UI screens need only LVGL 9.2.2 and `Metrics`. The P4 gets `UiClass::Expanded` (1280x800, diag >= 170) from new `BoardCaps`, with no screen change (`UiPolicy.h:5-9`).
7. The P4 board file is a new board directory with the same `ports/board.h` functions. The spike's display, touch and backlight code (`spikes/idf_p4_waveshare10/main/main.c`, `spike_pins.h`) is the source for it.
8. Pinned P4 set: IDF 6.0.2, LVGL 9.2.2, esp_lvgl_port 2.7.2 (D12), esp_lcd_jd9365 2.0.2, esp_lcd_touch 1.2.1, esp_lcd_touch_gt911 1.2.2; chip rev v1.3 (rev 100-199).
9. Open items: the LVGL sim glob picks up `serial_cli.cpp` (which includes Arduino.h) and the sim CMake points at a PIO libdeps path. graphify is not installed, so this report is grep-based.
10. Report: `/home/mfares/0.Projects/00.Signal_Generator-c21P4/_1.Plans/.cycle21-reports/scout-inventory.md`.
