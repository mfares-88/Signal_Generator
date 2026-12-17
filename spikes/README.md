# Cycle 19 ESP-IDF spikes (Phase 2, Track P)

Plan: `_1.Plans/19.TouchUI-Redesign-IDF-Spike_plan.md` rev 2, sections 5, 6.2 (P0-P2), 10.2.
Two minimal, self-contained ESP-IDF v6.0.2 projects, one per board, that answer "does the panel
light, does touch read, what does rotation cost" before the port cycle. They are thrown away by
the Phase 2 port cycle. Nothing in the main tree depends on `spikes/`, and nothing here includes
a main-tree file; the one exception is the S3 partition table, referenced by path (D14).

| Directory | Board | Status |
|---|---|---|
| `idf_s3_jc4827w543/` | Guition JC4827W543, ESP32-S3 N4R8, NV3041A QSPI 480x272, GT911 | P1: builds; bench pending |
| `idf_p4_waveshare10/` | Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1, chip v1.3, JD9365 DSI 800x1280, GT9271 | P0 skeleton; display code in P2 |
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
| espressif/esp_lvgl_port | 2.9.3 | 2.9.3 |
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

### Restoring the S3 after the spike

1. Run `spikes/verify_s3_regions.sh <port>`. Only on `REGIONS nvs=same fs=same` continue.
   On `DIFF`: do not boot or upload the main firmware; write the pre-spike image back first
   (`esptool --chip esp32s3 -p <port> --after no-reset write-flash 0 captures/cycle19/s3-pre-spike-<UTC>-4MB.bin`,
   the script prints the exact command), then verify again.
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
| P4 | P2 | pending | pending | rotation table (plan 5.9) added in P2 |
