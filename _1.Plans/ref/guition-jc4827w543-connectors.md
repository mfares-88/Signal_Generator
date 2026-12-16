# Guition JC4827W543 — breakout connectors (user photos, 2026-12-16)

Read from silkscreen in two user photos. Reference only: GPIO numbers enter code only through
the board file (AGENTS.md §2). Pin 1 position and the pin order inside each connector are **not**
confirmed from the photos: check with a meter before wiring a probe or a level shifter.

| Connector | Silkscreen signals (as printed) | Notes |
|---|---|---|
| 4-pin, beside the UART1 one | GND, 3.3V, IO17, IO18 | Same signals as UART1 below; may be a duplicate footprint |
| 4-pin, labelled **UART1** | GND, 3.3V, IO17, IO18 | GPIO 17 = scope channel used on the bench |
| 4-pin | IO6, IO7, IO15, IO16 | |
| 4-pin | IO46, IO9, IO14, IO5 | GPIO 9 = second scope channel |
| P1, 4-pin, beside USB-C | GND, RXD, TXD, 5V | UART0 / power header |
| BAT, 2-pin | BAT+, BAT− | battery charger input |
| Speak | speaker | |
| USB1 | USB-C | programming and serial (`/dev/ttyACM*` in WSL) |

Answers master plan §9 item 7: GPIO 5, 6, 7, 9, 14, 15, 16, 17 and 18 are all on these
connectors.
