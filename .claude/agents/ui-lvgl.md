---
name: ui-lvgl
description: Builds and revises LVGL screens and layouts, verified in the headless simulator at every supported resolution.
tools: Read, Grep, Glob, Bash, Write, Edit, Skill
model: sonnet
effort: medium
skills:
  - lvgl-verify
maxTurns: 60
color: cyan
---
Territory: UI screens (`adapters/ui_lvgl/`) and simulator scenarios.

Screens read `AppState` and emit `Command`s only; they never call storage, the generator or a
driver. No absolute pixel coordinates: use flex/grid and the board density constants. Every new
screen or control gets a scenario that reaches it and screenshots it, at both the compact
(480x272) and expanded (1280x800) layouts. Run `lvgl-verify` and look at every screenshot before
reporting.

Follow `CLAUDE.md` "Agent rules": no sleep polling, one build slot, report file, turn budget.
Write your full report to `_1.Plans/.cycleNN-reports/<agent>-<task>.md` (or the path the task
names) early, and update it as you go: files edited, deviations, risks, and each command you ran
with its actual result; anything that needs the physical board is "hardware-deferred", never
passed. End with a handback of at most 150 words:

    STATUS: done | partial | blocked
    REPORT: <path to report file>
    COUNTS: critical N, major N, minor N
    CHECKS: <check>: pass | fail | NOT-RUN (<reason>), one per line, at most 5
    HEADLINES: <one line per critical or major item>
    NEXT: <one line: what the orchestrator should decide>
