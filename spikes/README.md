# Cycle 19 ESP-IDF spikes (Phase 2, Track P)

Plan: `_1.Plans/19.TouchUI-Redesign-IDF-Spike_plan.md` rev 2, sections 5, 6.2 (P0-P2), 10.2.
Two minimal, self-contained ESP-IDF v6.0.2 projects, one per board, that answer "does the panel
light, does touch read, what does rotation cost" before the port cycle. They are thrown away by
the Phase 2 port cycle. Nothing in the main tree depends on `spikes/`, and nothing here includes
a main-tree file; the one exception is the S3 partition table, referenced by path (D14).

| Directory | Board | Status |
|---|---|---|
| `idf_s3_jc4827w543/` | Guition JC4827W543, ESP32-S3 N4R8, NV3041A QSPI 480x272, GT911 | P1: builds; bench pending |
| `idf_p4_waveshare10/` | Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1, chip v1.3, JD9365 DSI 800x1280, GT9271 | P2: builds; bench B-P4.3 serial OK after fix round, user rows pending |
| `common/spike_screen.{h,c}` | the one test screen (LVGL only), both boards | |

## Build front-end

**Decision for the spikes: `idf.py` only (plan D10).**

Evidence (recorded 2026-12-17):

- F9: the PlatformIO platform pinned in `platformio.ini`, pioarduino `55.03.313`, ships
  `framework-espidf` **v5.5.6** (`~/.platformio/platforms/espressif32/platform.json`:
  `"framework-espidf": {"version": ".../esp-idf/releases/download/v5.5.6.261115/esp-idf-v5.5.6.tar.xz"}`).
  `framework = espidf` on that platform cannot build an IDF 6.0 tree.
- Newer-platform record (GitHub releases of `pioarduino/platform-espressif32`, read 2026-12-17):
  the newest release is **`61.04.00`** (2026-11-19, "Arduino v4.0.0 based on ESP-IDF v6.1.1");
  its `platform.json` pins `framework-espidf` to **v6.1.1**
  (`.../esp-idf/releases/download/v6.1.1/esp-idf-v6.1.1.tar.xz`). Before it: `61.04.00-RC1`
  (IDF 6.1), `55.03.313` (IDF 5.5.6), `55.03.312` (IDF 5.5.5). **No pioarduino release carries
  ESP-IDF 6.0.x.** A PlatformIO front-end for the master plan's IDF v6.0.x target would therefore
  mean either IDF 6.1.1 (a deliberate version move, master 4.2) or a custom `framework-espidf`
  package. Not adopted in this cycle; the port cycle decides the main project's front-end with
  this record.

## Commands

```
spikes/build_spikes.sh [s3|p4]        build from scratch; writes spikes/.out/<board>.result and .build.log
spikes/flash_spike.sh <s3|p4> <port>  guarded flash (bench, orchestrator only)
spikes/verify_s3_regions.sh <port>    S3: compare nvs and spiffs with the pre-spike copies

# dry runs: no port is opened, esptool is never called
spikes/flash_spike.sh --check-only s3 <4 MB image .bin>         steps 1-2 and the main-firmware check
spikes/flash_spike.sh --check-only p4 <saved chip-id output>    steps 1-2, P4 backup hash, revision range
spikes/verify_s3_regions.sh --check-only <nvs.bin> <fs.bin> [<capture dir>]
```

`build_spikes.sh` sources `~/esp/esp-idf-v6.0.2/export.sh` when `idf.py` is not on the path,
removes `build/` and the generated `sdkconfig`, runs `idf.py -C <dir> build` and prints
`SPIKE <board> PASS|FAIL app_bytes=<n> bootloader_bytes=<n> warnings=<n> idf=<describe>`
(`warnings` counts compiler warnings for files under `spikes/`, including the managed components).

Component versions are exact pins in each `main/idf_component.yml`; the resolved set is the
committed `dependencies.lock` of each project. `managed_components/`, `build/`, `sdkconfig` and
`spikes/.out/` are git-ignored and never edited.

| Component | S3 | P4 |
|---|---|---|
| idf | 6.0.2 | 6.0.2 |
| lvgl/lvgl | 9.2.2 | 9.2.2 |
| espressif/esp_lvgl_port | 2.9.3 | **2.7.2** (deviation, see P4 section) |
| espressif/esp_lcd_st77916 | 2.0.2 | - |
| espressif/esp_lcd_jd9365 | - | 2.0.2 |
| espressif/esp_lcd_touch | 1.2.1 | 1.2.1 |
| espressif/esp_lcd_touch_gt911 | 1.2.2 (newest 1.2.x in the registry, 2026-12-17) | 1.2.2 |
| espressif/cmake_utilities (transitive) | 0.5.3 | 0.5.3 |

## S3 spike: what it does to the board

- Flash: writes only the bootloader (0x0), the partition table (0x8000, generated from the
  main project's `partitions_signalgen.csv`) and the app (0x10000). `flash_spike.sh` refuses any
  other offset set and contains no erase command.
- At run time it starts no radio and calls nothing that reads, writes or erases NVS, a file
  system or raw flash (plan 5.4, row P.2). The linked ELF holds no `nvs_flash_init`,
  `esp_wifi_init`, `esp_flash_write` or `esp_flash_erase*` symbol (checked with `nm` at P1).
- Before the write, `flash_spike.sh` reads the whole 4 MB flash plus the nvs (0x9000+0x7000)
  and spiffs (0x300000+0x100000) regions in the same download session; afterwards
  `verify_s3_regions.sh` reads the two regions again and must print `REGIONS nvs=same fs=same`.
- The 4 MB read becomes the pre-spike reference only when the board runs the **main firmware**
  (G9 F2): the app at 0x10000 has an `esp_app_desc_t` (IDF `esp_app_format/esp_app_desc.h`,
  at image offset 0x20) with `project_name` `arduino-lib-builder` (the name the Arduino core
  writes for the main firmware), not `spike_*`, and the boot banner of `src/main.cpp` inside the
  image extent. Otherwise the read is kept as `s3-refused-<UTC>-4MB.bin` and nothing is written:
  restore the main firmware first (below). So a second spike flash never takes a spike-state
  "pre-spike" reference.

### Restoring the S3 after the spike

1. Run `spikes/verify_s3_regions.sh <port>`. Only on `REGIONS nvs=same fs=same` with
   `REF ... valid=yes` (exit 0) continue. The reference is valid when its `-4MB.bin` exists, is
   4,194,304 B, matches its `.sha256`, holds the main firmware and its nvs/fs files are ranges
   of it (G9 F5).
   On `DIFF` with a valid reference: do not boot or upload the main firmware; write the pre-spike
   image back first
   (`esptool --chip esp32s3 -p <port> --after no-reset write-flash 0 captures/cycle19/s3-pre-spike-<UTC>-4MB.bin`,
   the script prints the exact command), then verify again.
   On `VERIFY-REGIONS STOP: the pre-spike reference is not usable`: do not write that image back
   and do not reset; restore `captures/cycle19/s3-cycle-start-4MB.bin` instead (the script prints
   the command only when that image verifies the same way), then steps 2 and 3.
   The `CYCLE-START nvs=... fs=...` line compares the regions with the cycle-start image; it is
   informational only, because the main firmware writes NVS and the file system in normal use.
2. Normal firmware upload of the main project (PlatformIO, last green Track U tag): it rewrites
   bootloader, table, `boot_app0` and app.
3. `STAT`, the saved list and the stored list over serial, compared with the bench reference
   (B-PRE.2).
4. Last resort only: the full 4 MB pre-spike image (`...-4MB.bin`, hash in `...-4MB.sha256`).

## S3 start-up (D13)

`main/nv3041_init.h` reproduces the bench-verified Arduino start-up of GFX Library for Arduino
1.7.0 on the ST77916 QSPI driver: SWRESET + 120 ms (driver reset, no reset line), the 92-command
Arduino table (ends SLPOUT + 120 ms, DISPON + 100 ms), INVON, MADCTL 0xC0. The ST77916 driver
also sends MADCTL 0x00 and COLMOD 0x55 between SWRESET and the table; the table overwrites both.
QSPI 32 MHz. Touch: GT911 at 0x5D, 100 kHz, raw coordinates, the TAMC_GT911 reset/address
sequence (driver `esp_lcd_touch_gt911` 1.2.2 performs the same sequence when given the address,
RST and INT). If the bench needs another orientation or colour sense, the values change in
`main/spike_pins.h` / `main/nv3041_init.h` and this section records what the panel needed.

## P4 spike (gate P2)

- **Revision guard (G9 F3):** `flash_spike.sh p4` accepts exactly the revision range the image
  was built for, `CONFIG_ESP_REV_MIN_FULL`..`CONFIG_ESP_REV_MAX_FULL` from the build's generated
  `build/config/sdkconfig.json` (now 100..199, v1.0-v1.99), which must equal
  `min/max_chip_rev_full` in the app image header; any revision outside stops the run.
- **Pin deviation (D12):** `esp_lvgl_port` is `==2.7.2` on the P4. 2.9.0-2.9.3 do not compile for
  the ESP32-P4 on IDF v6.0.2 (`esp_lvgl_port_disp.c:167: error: 'esp_lcd_dpi_panel_event_callbacks_t'
  has no member named 'on_frame_buf_complete'`); 2.8.0/2.8.0~1 need LVGL >= 9.3
  (`LV_COLOR_FORMAT_RGB565_SWAPPED`). 2.7.2 is the newest that builds with IDF v6.0.2 and LVGL 9.2.2.
  Its touch read aborts on an I2C error, so the spike registers its own LVGL pointer read that
  reports a failed read as released (the 2.9.3 behaviour).
- **Start-up data:** `main/jd9365_init.h` is the 10.1" table of `waveshare/esp32_p4_wifi6_touch_lcd_x`
  2.0.4 (200 entries, each with its BSP line); DSI timing is the `JD9365_800_1280_PANEL_60HZ_DPI_CONFIG_CF`
  macro of `esp_lcd_jd9365` 2.0.2 that the BSP uses; LDO_VO3 2500 mV, 2 lanes at 1500 Mbps, reset
  GPIO 27 active low, backlight LEDC PWM on GPIO 26 (5 kHz, 10 bit, active high), touch I2C 7/8 at
  400 kHz, address probed 0x5D then 0x14, RST/INT not connected, raw coordinates (LVGL rotates them).
- **Rotation (plan 5.9):** `SPIKE_ROTATION` (0/90/270, default 90) and `SPIKE_DSI_MODE`:
  `partial_swrot` (default; CPU `lv_draw_sw_rotate`), `partial_ppa` (PPA rotation,
  selects `LVGL_PORT_ENABLE_PPA`), `tear_full` and `tear_direct` (avoid_tearing with 2 DPI frame
  buffers; rotation 0 only, because the port's full/direct DSI flush draws the whole screen with
  the rotated resolution and rotates nothing). Partial modes: 2 x 1280x32 RGB565 draw buffers
  (81,920 B each, internal DMA RAM), one 81,920 B rotation (or PPA output) buffer, allocated by
  the port whenever `flags.sw_rotate` is set (so also at rotation 0), 1 DPI frame buffer of
  2,048,000 B in PSRAM, DMA2D copy. Boot prints an `FB` line with these figures and `bufs_fit`.
- **Fix round (B-P4.3 reset loop):** at 40 lines (3 x 102,400 B) the third internal DMA buffer did
  not fit (measured before the port call: RETENT_RAM largest free block 102,400 B, L2MEM 286,720 B).
  esp_lvgl_port 2.7.2 then frees its display context and buffers but still returns the display
  (`lvgl_port_add_disp_priv`, `esp_lvgl_port_disp.c` lines 362, 440-448, 470), so LVGL flushed
  through freed memory: `swap_xy is not supported`, DMA2D `writeback draw buffer failed`, then
  `assert failed: xQueueSemaphoreTake` on a NULL `trans_sem` and `SW_CPU_RESET`. Fix: 32 lines,
  and `lvgl_bufs_fit()` repeats the port's three allocations (same calls and caps) and frees them
  before calling the port; if they do not fit the spike prints `display=fail` instead of calling
  it. Bench: `captures/cycle19/C19-B-P4.3-serial-fix.log` (30 s, one boot).
- Build one mode: `idf.py -C spikes/idf_p4_waveshare10 -B <dir> -D SDKCONFIG=<dir>/sdkconfig -D
  SDKCONFIG_DEFAULTS="sdkconfig.defaults;<file with CONFIG_SPIKE_ROTATION_x=y and CONFIG_SPIKE_DSI_MODE_x=y>" build`.

| Mode | Rotation | render_us_avg | flush_us_avg | fps_x10 | Buffers | Tearing (user) |
|---|---|---|---|---|---|---|
| partial_swrot | 0 | 9751 | 1492 | 285 | 2 x 81,920 B + 81,920 B + 1 FB | pending |
| partial_swrot | 90 | 9877 | 20236 | 285 | 2 x 81,920 B + 81,920 B + 1 FB | pending |
| partial_ppa | 90 | 9918 | 19613 | 285 | as above (PPA output buffer) | pending |
| tear_full | 0 | pending | pending | pending | 2 FB x 2,048,000 B | pending |
| tear_direct | 0 | pending | pending | pending | 2 FB x 2,048,000 B | pending |

Measured in the fix round (B-P4.4, 2026-12-17, chip v1.3, `frames=143` each over 5 s, HEAP
`internal_free=232419` (swrot) / `232123` (ppa) after start-up). All three are at the LVGL refresh
cap (33 ms, about 30 fps); rotation adds about 18-19 ms of flush per frame, CPU and PPA alike.
tear_full and tear_direct were not flashed in this round.

## Serial lines (plan 5.6)

```
SPIKE board=<s3_jc4827w543|p4_waveshare10> idf=<ver> lvgl=<ver> chip_rev=<major>.<minor> res=<w>x<h> rot=<deg> psram=<bytes>
SPIKE display=ok|fail touch=<ok|absent> bl=on
TOUCH x=<n> y=<n>                      (at most 5 lines a second while pressed)
ROT mode=<name> rot=<deg> frames=<n> render_us_avg=<n> flush_us_avg=<n> fps_x10=<n>
HEAP internal_free=<n> psram_free=<n>
```

`display=ok` means every panel command was accepted by the bus driver; the panel cannot be read
back, so the picture itself is the user's check (U-S3.1-U-S3.3). `ROT` is measured once after
boot over 5 s of whole-screen invalidation: frame = LVGL `REFR_START`->`REFR_READY` for frames
that rendered; flush = flush_cb call time plus time waiting for the flush to finish; render =
frame - flush. The frame rate is capped by the LVGL refresh period (`CONFIG_LV_DEF_REFR_PERIOD`,
33 ms as in the main firmware, i.e. at most about 30 fps).

## Results

| Board | Build | Bench (display / touch / regions) | ROT | Notes |
|---|---|---|---|---|
| S3 | see `spikes/.out/s3.result` | pending (orchestrator, plan 10.2) | pending | |
| P4 | see `spikes/.out/p4.result` | serial: display=ok touch=ok bl=on, one boot in 30 s (fix round); picture and touch: user | 28.5 fps at rot 0 and 90 | rotation table above |
