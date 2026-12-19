# Waveshare ESP32-P4 10.1" — 40-pin header and chip (user-supplied, 2026-12-16)

Source: user screenshots (esptool output and the vendor header drawing). Reference only: GPIO
numbers enter code only through the P4 board file (AGENTS.md §2). Confirm against the vendor
schematic when the board file is written (Phase 2).

**Chip:** ESP32-P4, revision **v1.3**, dual core + LP core, 400 MHz, 40 MHz crystal. esptool
warns "ESP32-P4 has no chip ID. Reading MAC address instead." Seen in WSL on `/dev/ttyACM2`
(USB bind as set up by the user). The build must target this revision (below v3.0): check the
ESP-IDF revision options against the vendored IDF / espressif-docs in Phase 2, not from memory.

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | GPIO48 | 2 | GND |
| 3 | GPIO47 | 4 | GPIO52 |
| 5 | GPIO46 | 6 | GPIO51 |
| 7 | GND | 8 | GPIO50 |
| 9 | GPIO32 | 10 | GPIO49 |
| 11 | GND | 12 | GPIO35 |
| 13 | USB DP | 14 | GPIO34 |
| 15 | USB DM | 16 | GND |
| 17 | GPIO25 | 18 | GPIO31 |
| 19 | GPIO24 | 20 | GPIO30 |
| 21 | GND | 22 | GPIO29 |
| 23 | GPIO22 | 24 | 3V3 |
| 25 | GPIO21 | 26 | GPIO28 |
| 27 | GND | 28 | GPIO4 |
| 29 | GPIO5 | 30 | GPIO3 |
| 31 | RXD (GPIO38) | 32 | GND |
| 33 | TXD (GPIO37) | 34 | GPIO2 |
| 35 | GND | 36 | SCL (GPIO8) |
| 37 | 5V | 38 | SDA (GPIO7) |
| 39 | 5V | 40 | 3V3 |

User note: the board is connected to WSL, so automated agent-driven testing on it (flash, serial,
UI) can be planned for the P4 UI work.
