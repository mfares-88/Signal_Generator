---
name: run-pipeline
description: Runs the verification pipeline (loops A-D) and returns a compact result. Use to check a change before reporting it complete.
---

# run-pipeline

> **Status: contract only.** The tooling this skill drives does not exist yet. It is built in
> phase 1 (skeleton with loops C and D), extended by each later phase of `_1.Plans/11.Master-Execution_plan.md`. Until then, running this skill must report
> `"status":"blocked"` with the reason "loop not built" - never a pass.

## Purpose

Single entry point for every automated gate.

## Contract (what the finished loop must do)

- `tools/run_pipeline.sh --logic | --firmware | --sim | --studio | --all`
- Loop D (`--firmware`): build every supported board and check the binary against its app partition size.
- Print one line per loop: name, exit code, first failing message, artifact path.
- Never skip a loop silently: a loop that cannot run prints NOT-RUN and the reason, and the overall result is not a pass.

## Command (reserved)

`tools/run_pipeline.sh --all`

## Pass means

Every requested loop exits 0. NOT-RUN is reported as NOT-RUN.

The phase that builds this loop replaces this file with the real procedure and removes the status
note. It may not weaken the contract above without an `architect` change.
