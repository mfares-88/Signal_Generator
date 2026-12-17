# sim/device

`sim_device`: the core as a PC program speaking the link protocol (plan 20, section 6.7). Loopback only.

- `build.sh` builds `build/sim_device` (C++17, `-Wall -Wextra -Werror`, ASan and UBSan).
- `run_fixtures.mjs <ws|tcp> --bin build/sim_device` runs the simulator rows of `contracts/fixtures/protocol`
  (rows with `"board": true` are skipped); `run_fixtures.mjs <ws|tcp> --host <ip>` runs only the board rows.
- `tools/board_fill.mjs`, `board_clean.mjs`, `board_powercut.mjs`: bench tools for the board (rows B-FW.6-8, B-FW.14).
  `board_powercut.mjs --sim` runs the same checks against the simulator to test the tool itself.
- `tools/board_stop_latency.mjs` (row B-FW.15): `stop` ack time on TCP while WebSocket loops `profile.compile` and stored
  `profile.apply`; `--host IP --n 50`, or `--sim build/sim_device` against the simulator. Prints `stop_ms_max stop_ms_p95 n`.
- `tests/selftest.mjs` tests the runner (it must fail when it should), the control channel (`load`, `reset`, `drop`,
  `damage`, `fail-sync`), the coverage rule, `--proto1`, and the tools against the simulator.
- `device.cpp` is the composition (store on a stdio file, profile library, executor with a simulated engine);
  `sysio.cpp` holds the operating-system calls, because `<unistd.h>` declares a function named `link`.
