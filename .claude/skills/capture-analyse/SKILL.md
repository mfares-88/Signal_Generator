---
name: capture-analyse
description: Analyses a committed PicoScope CSV capture against a profile and reports per-edge error and spread. Use when a new file appears under captures/ or the user asks whether a bench capture matches.
---

# capture-analyse

> **Status: contract only.** The tooling this skill drives does not exist yet. It is built in
> phase 3 (first script) and phase 6 (shared importer) of `_1.Plans/11.Master-Execution_plan.md`. Until then, running this skill must report
> `"status":"blocked"` with the reason "loop not built" - never a pass.

## Purpose

Turn a bench capture into numbers, so the human's job is the capture and not the measurement.

## Contract (what the finished loop must do)

- Input: a CSV exported from PicoScope (crank + cam channels, optional debug-pin channel) and a profile.
- Digitise with hysteresis (zero-crossing with arming threshold for VR), find revolutions, convert time to angle using the crank as the ruler, average over cycles.
- Report: per-edge mean error and spread in degrees and microseconds, worst edge, cycles used, what the capture did not cover.
- Write the report next to the capture.

## Command (reserved)

`tools/run_pipeline.sh (invoked directly: tools/capture/analyse.py <csv> <profile.json>)`

## Pass means

Every edge within the tolerance stated in the plan for that phase. A partial capture is never a pass.

The phase that builds this loop replaces this file with the real procedure and removes the status
note. It may not weaken the contract above without an `architect` change.
