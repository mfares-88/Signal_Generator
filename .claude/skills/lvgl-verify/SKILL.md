---
name: lvgl-verify
description: Loop A - builds the headless LVGL simulator, runs touch scenarios, audits widget geometry and produces screenshots for review. Use after any change to UI screens or the app contract.
---

# lvgl-verify

> **Status: contract only.** The tooling this skill drives does not exist yet. It is built in
> phase 2 of `_1.Plans/11.Master-Execution_plan.md`. Until then, running this skill must report
> `"status":"blocked"` with the reason "loop not built" - never a pass.

## Purpose

Prove a UI change lays out and behaves correctly at every supported resolution without hardware.

## Contract (what the finished loop must do)

- Build the host_sim board (RAM framebuffer, virtual ticks, no SDL/X11).
- Run every scenario under `sim/lvgl/scenarios/` at 480x272 and 1280x800.
- Write a widget-tree JSON and PNG per checkpoint under `sim/artifacts/`.
- Fail on: widget outside the screen, overlapping clickable siblings, touch target below the board minimum, allocation above the board threshold, any compiler warning.
- Then the agent opens every PNG and checks text clipping, alignment, contrast and state feedback.

## Command (reserved)

`tools/run_pipeline.sh --sim`

## Pass means

Zero audit failures AND every screenshot inspected. A new screen or control without a scenario is a failure.

The phase that builds this loop replaces this file with the real procedure and removes the status
note. It may not weaken the contract above without an `architect` change.
