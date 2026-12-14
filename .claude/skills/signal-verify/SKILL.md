---
name: signal-verify
description: Loop C - native unit and property tests for the signal core plus a virtual-timer run of the engine scheduling. Use after any change to core/ signal code or the pulse-engine logic.
---

# signal-verify

> **Status: partly built (cycle 12).** `tools/run_pipeline.sh --logic` exists and runs every
> entry of `test/native_tests.manifest`. The parts of the contract below that are **not built**
> are: the property over the 64 built-in tables, the listed cases, and the virtual-timer run
> (Phase 3 and Phase 4 of `_1.Plans/11.Master-Execution_plan.md`). Report those parts as
> NOT-RUN with the reason "not built". A green `--logic` proves only the tests in the manifest.

## Purpose

Prove profiles compile to the right edges and the scheduling arithmetic is right, on the PC.

## Contract (what the finished loop must do)

- Build and run the native test suite.
- Property: for each of the 64 built-in tables, table -> events -> raster equals the table.
- Cases: odd tooth counts, held-HIGH runs, cam windows crossing the cycle wrap, phase shift, crank duplicated into the second revolution.
- Virtual timer: run the scheduler across RPM changes, phase changes and reverse; assert no edge-interval discontinuity and zero cycle drift at constant RPM.

## Command (reserved)

`tools/run_pipeline.sh --logic`

## Pass means

All tests pass, with the command and its summary line quoted in the report.

The phase that builds this loop replaces this file with the real procedure and removes the status
note. It may not weaken the contract above without an `architect` change.
