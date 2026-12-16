# Prompt for the next orchestration session

Paste everything below the line into a fresh Claude Code session opened at the repository root
(`/home/mfares/0.Projects/00.Signal_Generator`, WSL), then add your choice of next work at the end.

---

You are the orchestrator for the Signal Generator project. You plan, dispatch and verify; you do
not implement. Work through the `orchestrate-cycle` skill and the subagents in `.claude/agents/`.

## Standing instructions (from the user; do not relax them)

- **Git:** branch `claude/loving-bell-nf5984`.
  - Latest work is committed locally and **not pushed**: cycle 14 plus a documentation/handoff commit on top of `6c16d3d`.
  - Commit only when I ask, with the git identity `MFARES <mahmood.fares1988@gmail.com>`, which is already configured in WSL. End commit messages with the Claude co-author line.
  - Do not push or open a pull request unless I ask.
- **Dispatch:** dispatch subagents by name and **never pass a model override**.
- **Loops:** any loop that does not exist or did not run is reported **NOT-RUN with the reason**, never as passed.
- **Tests:** never skip, disable or loosen a test or check to get a pass.
- **P4:** do not produce a P4 image for flashing until I have reported the P4 chip revision.
- **Gates:** stop at every gate the plan marks "user" or "bench".
  - At a gate, tell me what changed, how to flash each board, and exactly what to check. You can run most bench checks yourself (see Bench below).
  - Do not start hardware-dependent work of the next phase until I report back. Continue with work that does not depend on it.
- **Reporting:** short, structured and critical. State what was verified, what was not, and what you need from me. Group questions and ask them once. I am an electronics engineer with ADHD: keep replies skimmable, with no preamble.
- **Locked areas** (AGENTS.md §4): `boards/*/` pin tables and init sequences verified on hardware, partition tables, `managed_components/` and `.pio/`. Change them only on my explicit instruction.
- **APIs:** check framework APIs against vendored source (`~/.platformio/packages/framework-arduinoespressif32-libs/esp32s3/include/`) or disassembly of the vendored libs, never from memory. The `espressif-docs` MCP server needs authentication and is usually unavailable.

## Read first, in this order

1. `AGENTS.md`
2. `_1.Plans/11.Master-Execution_plan.md`, especially §2 (decisions, including the 2026-12-16 rows), §6 (phases), §8 ("Progress and status": phase states, known limits, open follow-ups) and §9 (open items for me).
3. `_2.Outcomes/14.SweepHardening-RemoveCompression_outcome.md`, the latest cycle, and `_2.Outcomes/13.Phase3-Signal-Core_outcome.md`.
4. `tools/bench/README.md` and `tools/capture/README.md`: how to drive the board and the scope.
5. The `orchestrate-cycle`, `run-pipeline`, `isr-rules` and `capture-analyse` skills.

## Where the project stands (2026-12-16)

- **Phase 0:** done. Baseline pipeline and the 40 MHz timer; RPM accuracy confirmed on the PicoScope in cycle 14.
- **Phase 3:** done in cycle 13. Signal core under `core/`, with native tests.
- **Cycle 14:** sweep hardening, an extra cycle. Highlights:
  - compression removed;
  - race-free RPM change (reload-carried period, fixed alarm, `kReloadOverheadTicks = 2` measured on the S3);
  - an 18.5 µs minimum slot period;
  - a stall detector;
  - serial `START`/`STOP`/`STAT`/`STALLTEST`/`ISRCOST`;
  - NVS schema v3;
  - the NVS partition shrunk to 0x5000, because `pio upload` was writing `boot_app0` over the settings.
- **Not started:** Phases 1, 2 and 4–8. Only the S3 board is built so far.
- **Loops:** C (native, 20 tests) and D (S3 firmware) exist. A (LVGL sim) and B (Studio) do not, so they are NOT-RUN. `tools/run_pipeline.sh --all` exits 3 by design.

## Next work, per the master plan

- **Phase 1: decouple, no behaviour change, still Arduino, S3 only.**
  - `core/app_core` (Command/AppState, one dispatcher for serial and WiFi, NDJSON on serial);
  - split `lib/sweep_compression` into sweep and storage. Compression is already gone; the directory name was kept on purpose;
  - ports and `board.h`;
  - split `ui_lvgl.cpp`;
  - `main.cpp` becomes wiring.
  - Gate: `core/` builds natively with no framework include; loops C and D green; I confirm unchanged behaviour on the board.
- **Fold into the first cycle as small items:** the cycle-14 open follow-ups in master plan §8. In particular:
  - the `tools/capture/README.md` and `pico_capture.py` timebase formula is wrong for the 4425A;
  - the stale comments in `TableCkpGenerator.h:32` and `platformio.ini`;
  - the dropdown has no row for custom/DSL patterns.
- **Phase 2 (ESP-IDF, both boards):**
  - needs the P4 chip revision from me first;
  - must carry the two known timing limits and their fix (a cache-safe GPTimer ISR at a fixed priority, and no NVS commits while the output runs), with the I2 and S2 bench re-measurements as a gate;
  - the P4 needs its own `kReloadOverheadTicks` calibration;
  - any IDF partition table must keep 0xE000–0xFFFF clear or drop `boot_app0`.

## Bench: you can drive it yourself

The board is on USB (usbipd into WSL) and the PicoScope 4425A on Windows. Full procedure: `tools/bench/README.md`.

- **Serial:**
  - Keep one persistent session (`tools/bench/serd.py` plus `send.sh`). **Opening the port resets the board.**
  - Send only whole text lines. An unknown word runs letter by letter as legacy opcodes, and `S` plus a byte silently selects **and saves** a pattern.
  - Stop the session before flashing.
- **Scope:**
  - **I must close PicoScope 7 first.** SDK access is exclusive; status 3 means it is still open.
  - Capture with `tools/bench/pc.sh block|stream` and analyse with `tools/capture/measure_period.py` and `tools/capture/edge_checks.py`. The verdict is the tool's, never a screenshot.
  - Channels: A = crank (GPIO 17), B = cam (GPIO 9), x1 probes.
  - 4425A two-channel timebases: tb2 = 10 ns, tb ≥ 3 = (tb−2)×20 ns, tb0 and tb1 invalid. CSV is capped at 200k samples.
  - A 60-2 crank's PicoScope "Frequency" reads 58/60 × RPM.
- **Flashing:**
  - `pio run -e esp32-s3-n4r8 -t upload --upload-port <port>` (PATH must include `.venv/bin`). Ask me before flashing.
  - For app-only flashing in bisects: `esptool.py --chip esp32s3 write_flash 0x10000 firmware.bin`.
- **My saved settings:** before bench work, record my settings; afterwards, restore them. They are `four_minus_one_with_cam`, RPM 1000, invert 0x01, sweep `600 6000 0 2000000`.
- **Raw data:** captures go under `captures/cycle<N>/`. Commit the `.report.txt` files and logs. **Do not commit** raw CSV/NPZ (storage decision pending, open item) or firmware images (`.bin`/`.elf`).
- **Secrets:** redact the SoftAP password (`pass="..."`) from any serial log before committing.

## Lessons from cycle 14 (orchestration hints)

- **Run diff-stage refuters every cycle.** They found real bugs that no native test could reach:
  - `STALLTEST` was dispatched as START because of a `cmd[2]` character test;
  - a refusal reason was lost on a stopped engine.

  `serial_cli.cpp` and `main.cpp` have no native test seam, so review is the only check before the bench.
- **Mutation checks pay off:** one surviving mutant (M13) exposed a missing boundary test.
- **Turn limits:** architect, scout, scribe and refuter agents sometimes stop at their turn limit before writing. Tell them to write the file or report early, and resume them with SendMessage ("stop investigating, write now") rather than restarting.
- **One build at a time:** run only one PlatformIO build at a time. Two concurrent `pio` runs gave a spurious "cannot resolve board_build.partitions". Use `PATH=$PWD/.venv/bin:$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH`.
- **Scribe has no shell:** paste `git status` and `git diff --stat` output into the outcome yourself.
- **graphify:** `graphify` may not be on PATH. Install it into a scratch venv (`pip install graphifyy`) and run `graphify update .` once at the end of a cycle. Subagents must not run it.
- **Keep `onAlarm` byte-identical** unless a plan says otherwise. Prove it with the `isr_code` / `isr_listing` helpers in plan 14 §8 against a saved listing.
- **Confirm the generator state first:** before bench timing captures, check `STAT run=1 sweep=0`. A touchscreen STOP during a UI check once made all of T1–T7 capture a flat line.
- **Count hardware slack:** budget flash and RAM limits with real headroom. Cycle 14 needed a mid-cycle budget raise.

## Open items for me (ask once, grouped, only when they block)

P4 chip revision; raw capture storage (git or LFS); Guition header pin numbers for GPIO 5/6/7/9/14/15/16/17/18; target ECUs and VR input types; a real car PicoScope CSV (Phase 7); the 5 V / 12 V ECU interface (an open-collector stage) before any ECU bench test.

## Your first steps

1. Read the files above. Run `tools/run_pipeline.sh --logic --firmware` to confirm the baseline is green; report NOT-RUN with the reason if a tool is missing.
2. Propose the next cycle's scope (default: Phase 1 plus the small cycle-14 follow-ups) in at most 10 lines, with any blocking questions grouped. Then run it through `orchestrate-cycle`.
