---
name: run-pipeline
description: Runs the verification pipeline (loops A-D) and returns a compact result. Use to check a change before reporting it complete.
---

# run-pipeline

## Purpose

Single entry point for every automated gate.

## Contract (what the finished loop must do)

- `tools/run_pipeline.sh --logic | --firmware | --sim | --studio | --all`
- Loop D (`--firmware`): build every supported board and check the binary against its app partition size.
- Print one line per loop: name, exit code, first failing message, artifact path.
- Never skip a loop silently: a loop that cannot run prints NOT-RUN and the reason, and the overall result is not a pass.

This contract may not be weakened without an `architect` change.

## What exists

| Loop | Flag | State | Covers |
|---|---|---|---|
| C - logic | `--logic` | built (cycle 12) | Every entry of `test/native_tests.manifest`: DSL lexer / validator / compiler, pattern migration, slot-period maths, built-in table golden fixture, capture period-measurement self-test (Python), signal core (model, record codec and its sanitised fuzz, table ⇄ events over the 64 built-ins, profile compiler, VR derivation, DSL ⇄ profile parity, reference-model fixture check, `core/` purity scan). Not yet: the virtual timer (Phase 4) |
| D - firmware | `--firmware` | built (cycle 12) | `pio run -e esp32-s3-n4r8`; a freshly built `firmware.bin` against the app size in the BUILT `.pio/build/<env>/partitions.bin` (cross-checked with the `app` row of the CSV PlatformIO resolves; a mismatch FAILs). RAM and flash are reported, not gated. The P4 board joins in Phase 2 |
| A - LVGL sim | `--sim` | built (cycle 17): 480×272 gating, 1280×800 smoke | `sim/lvgl/run_sim.sh`: host LVGL 9.2.2 build of the device screen code (`boards/host_sim`), scripted scenarios, geometry audit with `sim/lvgl/audit_baseline.txt` waivers and `expected_fail.txt`, PNGs under `.pipeline/sim/`. Contrast, legibility, touch and timing are hardware-only |
| B - Studio | `--studio` | built (cycle 20, plan 20 section 6.9): PASS when the editor scope and the link scope (sim_device) both pass; PARTIAL while sim/device sources are missing; `link-board` (bench) is never run here | `studio/tools/loop_b.sh`: Node 20, wasm verify, editor project, fixtures over ws and tcp, link project, 9 verbs, named screenshots |

## Procedure

1. From the repository root run the flags for the loops you were asked for, e.g.
   `tools/run_pipeline.sh --logic --firmware`. Use `--all` for a full report.
2. Read standard output only: one `LOOP` line per loop and a final `PIPELINE` line.
   `LOOP <id> <name> <PASS|FAIL|NOT-RUN> exit=<n|-> ... artifact=<path> msg=<text>`
3. On FAIL open the files under the `artifact` path (`*.build.log`, `*.run.log`,
   `summary.txt`, `*.size.txt`). Do not paste whole logs into a report.
4. Report every `LOOP` line verbatim, the script's exit code, and for loop D the `image`,
   `limit`, `ram` and `flash` values.

Exit code: 0 = every requested loop passed; 1 = a loop failed; 3 = nothing failed but a loop is
NOT-RUN; 4 = nothing failed and nothing is NOT-RUN, but a loop is PARTIAL (part of its contract
is not built); 2 = usage error. A PARTIAL loop never prints PASS.

Options (environment): `PIPELINE_CLEAN=1` clean firmware build; `CXX` host compiler;
`PIPELINE_OUT` artifact directory (default `.pipeline/`, git-ignored);
`PIPELINE_SELFTEST_APP_LIMIT=<bytes>` must match `^[1-9][0-9]*$` (else exit 2) and can only
tighten the limit: effective limit = min(built app size, value). There is no option that skips a
test or a check.

Interpreter: `python3` from `PATH`, must be Python 3.8 or newer (checked with `python3 -I -S`).
Otherwise loop C is NOT-RUN with the reason; it is never passed.

Fail-closed checks: loop C FAILs if a test modifies tracked files. Any loop that prints other
than exactly one `LOOP` line makes the pipeline FAIL. Manifest rules (`tools/run_pipeline.sh`):

- Listing: every file matched by `test/test_*.cpp`, `tools/capture/test_*.py`, `test/*.py` or
  `contracts/**/*.py` (`find contracts -name '*.py'`) must appear in field 3 (sources or script)
  of an entry in `test/native_tests.manifest`. An unlisted file FAILs loop C with
  `<file> is not listed in test/native_tests.manifest`. Flags and run arguments do not count.
- A `python` entry must list exactly one `.py` file in field 3, else FAIL with
  `<name>: python entry must list exactly one script`.
- A run argument (field 4) starting with `--write` FAILs with
  `<name>: --write is not allowed in run arguments`.

Cloud sessions: loop D trusts the session's proxy CA through `tools/cloud/pio_trust_proxy.sh`
and retries once on `CERTIFICATE_VERIFY_FAILED`. Certificate verification is never disabled.
A blocked telemetry host (`collector.platformio.org`) is harmless.

## Pass means

Loop B keys on its `LOOP` line and in `summary.txt`: `scope=editor+link link=PASS webserial=hardware-deferred`
on PASS; `scope=editor link=FAIL` or `NOT-RUN` otherwise. Web Serial and the real board are never
part of loop B's PASS.

Every requested loop reports PASS (a PARTIAL loop B line also shows `exit=0`; the status word, not
the exit field, decides). NOT-RUN is reported as NOT-RUN, never as passed. PARTIAL is reported as
PARTIAL, never as passed; a report quotes the loop B line whole. `--all` is `PARTIAL` (exit 4) when
A, C and D pass and B is PARTIAL; that is the best result until the device link exists (Phase 5).

Adding a native test is one line in `test/native_tests.manifest` (owner: `firmware-core`).
Changing what a loop checks is a gate change and needs the `architect`.
