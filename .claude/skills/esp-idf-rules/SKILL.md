---
name: esp-idf-rules
description: Project conventions for ESP-IDF work on the ESP32-S3 (Guition JC4827W543) and ESP32-P4 (Waveshare 10.1") boards - build layout, components, board files, sdkconfig. Use for any platform, board or build-system change.
---

# ESP-IDF conventions for this project

Target framework: ESP-IDF **v6.1.x**, a standard ESP-IDF project that builds with `idf.py` (PlatformIO `framework = espidf` may wrap the same tree if the phase-2 spike confirms it). Dependency decisions and the reasons are in
`_1.Plans/11.Master-Execution_plan.md` section 4. Re-check versions there before adding anything.

## Layout

```
boards/<board>/        one component per board: board.c, board_caps, pins.h, sdkconfig.defaults.<board>
platform/esp/          chip-independent IDF code: pulse engine, stores, transports
main/                  app_main: construct, wire, start tasks - nothing else
core/                  portable; plain CMake library, also built natively
```

Build one board: `idf.py -B build/<board> -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/<board>/sdkconfig.defaults.<board>" build`

## Rules

- Dependencies are declared in `idf_component.yml` with **exact pinned versions**; commit
  `dependencies.lock`. No moving tags.
- Use the Component Registry (`components.espressif.com`) - prefer `espressif/*`, then the board
  vendor's namespace (`guition/*`, `waveshare/*`). A community component needs a stated reason.
- One `lv_conf.h` / LVGL Kconfig set shared by target and simulator; differences in a small
  `SIM` block only.
- Never edit files under `managed_components/`.
- A board file is the only place a GPIO number may appear.
- S3 and P4 differ in: CPU architecture, display bus (QSPI vs MIPI-DSI), WiFi (built-in vs
  `esp_hosted` to the on-board ESP32-C6), PSRAM size. All of these are `BoardCaps` or board-file
  matters, never `#ifdef` in shared code.

## Before using an API

Look it up: `espressif-docs` MCP server, or the header under `$IDF_PATH/components/` or
`managed_components/`. Confirm it exists in the IDF version in use and on both chips when the code
is shared. State in your report which source you checked.

## Board facts

`boards/<board>/README.md` records pins, controller, init sequence source and what has been
verified on hardware. The JC4827W543 facts come from the vendor package `guition/guition_boards`,
which itself marks that board "hardware unverified" - treat display init as unproven until it has
been seen working on the bench.
