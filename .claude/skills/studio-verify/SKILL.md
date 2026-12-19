---
name: studio-verify
description: Loop B - runs the Profile Studio editor tests, then the device link against the host simulator sim_device (protocol fixtures, link tests, verbs, screenshots). Use after any change to studio/, sim/device or the wire protocol.
---

# studio-verify

## Purpose

Prove the Studio and the device agree on the protocol and that the editor and the device link work,
with no board. The procedure is `studio/tools/loop_b.sh`, run by `tools/run_pipeline.sh --studio`
(plan 20, section 6.9).

## Procedure (what the runner does, in order)

1. Node 20 or newer. 2. The wasm module matches its sources (`tools/wasm/build.sh --verify`).
3. The wasm fixtures. 4-5. Playwright and Chromium installed (`npm --prefix studio ci`, then
`npx playwright install chromium`); missing means NOT-RUN with the reason, never a pass.
6. Playwright project `editor` (`min_tests.txt`; no skipped, no flaky).
7. `sim/device` sources and g++ and cmake present; missing sources give PARTIAL, a missing tool NOT-RUN.
8. Build `sim_device` (`sim/device/build.sh`).
9. Protocol fixtures over `ws` and `tcp`: `sim/device/run_fixtures.mjs <ws|tcp> --bin ...`. The expected
   total is the number of non-board rows that list the transport, counted from the files
   (`contracts/fixtures/protocol`). Board rows are skipped; they run only on the bench.
10. Playwright project `link` (never `link-board`), run last; `min_link_tests.txt` pins the count.
11. Coverage: the nine protocol-2 verbs (`hello`, `profile.*`, `phase.set`) must each be counted above
    zero in `<artifact>/coverage/cov.*.txt`.
12. Named screenshots in `studio/tools/link_shots.txt`: PNG files over 1,000 bytes, at least 8.

The runner writes `<artifact>/summary.txt` (`status=`, `exit=`, `keys=`, `msg=`). Keys on PASS:
`scope=editor+link link=PASS webserial=hardware-deferred`, plus `tests=`, `link_tests=`, `proto_ws=`,
`proto_tcp=`, `verbs=9/9`, `shots=`.

## Command

`tools/run_pipeline.sh --studio`

## Pass means

Editor tests and link tests all passed (none skipped, none flaky), fixtures over both transports ran
every expected row with no failure, all nine verbs were exercised, and the named screenshots exist.
This says nothing about a real board, Web Serial (hardware-deferred), the firmware store or the
firmware listener. The link-board project runs only on the bench with `STUDIO_DEVICE_URL`.
"Screenshots inspected" is a review step of the orchestrator, not part of this result.
