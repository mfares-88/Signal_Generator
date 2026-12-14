---
name: studio-verify
description: Loop B - starts the host device simulator and runs the Profile Studio Playwright suite against it. Use after any change to studio/ or the wire protocol.
---

# studio-verify

> **Status: contract only.** The tooling this skill drives does not exist yet. It is built in
> phases 4-5 of `_1.Plans/11.Master-Execution_plan.md`. Until then, running this skill must report
> `"status":"blocked"` with the reason "loop not built" - never a pass.

## Purpose

Prove the Studio and the device agree on the protocol and that editor workflows work, with no board.

## Contract (what the finished loop must do)

- Start `sim/device` (the firmware core built for the PC, speaking NDJSON over WebSocket).
- Run the Playwright suite in `studio/tests/` using the `sim` transport (see the `webapp-testing` skill for server lifecycle).
- Cover: hello/capabilities, every verb round-trip, edit -> save -> reload, live apply, backup/restore, behaviour on disconnect.
- Save screenshots of each editor state.

## Command (reserved)

`tools/run_pipeline.sh --studio`

## Pass means

All tests pass and screenshots inspected. Web Serial itself cannot be tested headlessly; report it as hardware-deferred.

The phase that builds this loop replaces this file with the real procedure and removes the status
note. It may not weaken the contract above without an `architect` change.
