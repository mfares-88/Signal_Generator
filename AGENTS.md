# Signal Generator — agent rules

Architecture, verification and graphify rules for every coding agent in this repository. Process
rules (git, dispatch, reporting, handoff) live in `CLAUDE.md`, which imports this file.
Roadmap and target architecture: `_1.Plans/11.Master-Execution_plan.md`.

## 1. How work is run

- Work is delivered in cycles using the `orchestrate-cycle` skill.
- Subagents live in `.claude/agents/` (each file sets its model); skills in `.claude/skills/`.
  Original roster rationale: `_1.Plans/10.Subagent-Roster_report.md`.
- Every agent edits only its own territory (ownership map in `orchestrate-cycle`).
- Orchestrator protocol, dispatch, report files and handback format: `CLAUDE.md`.

## 2. Architecture rules (never violate)

- Dependencies point inward: adapters and platform depend on `core/`; `core/` depends on nothing
  but the C++ standard library. No Arduino, ESP-IDF, FreeRTOS or LVGL include in `core/`.
- No board or chip `#ifdef` in `core/` or UI screens. Boards differ by which board component is
  built and by the runtime `BoardCaps` struct. A GPIO number appears only in a board file.
- UI, WiFi/USB link and CLI send `Command`s and read `AppState`; they never call each other,
  storage, or the generator.
- ISR code follows the `isr-rules` skill.
- Shared contracts change only through the `architect` and the contract gate
  (`architecture-contracts` skill).

## 3. Verification (a task is not complete until this is done)

- Run every applicable loop through `tools/run_pipeline.sh` (skill `run-pipeline`):
  A = LVGL simulator, B = Studio vs simulated device, C = native logic tests, D = firmware build.
- A loop may report **PARTIAL** (pipeline exit code 4) when only part of its defined scope can run:
  loop B reports PARTIAL while the device link is not built (editor scope only). PARTIAL is never
  reported or implied as PASS; the verdict order is FAIL > NOT-PASS > PARTIAL > PASS.
- NOT-RUN reporting and the never-loosen-a-test rule: `CLAUDE.md`, Standing rules 3 and 4.
- Timing, jitter, display and touch behaviour are **hardware-only**. List them as deferred; they
  pass only after a PicoScope capture has been analysed (`capture-analyse`).
- Framework API checks: `CLAUDE.md`, Standing rules 7 (which sources: `esp-idf-rules` skill).

## 4. Locked areas

Listed in `CLAUDE.md`, Standing rules 6.

## 5. graphify

This project has a knowledge graph at `graphify-out/` with god nodes, community structure, and
cross-file relationships.

When the user types `/graphify`, use the installed graphify skill or instructions before doing
anything else.

Rules:
- For codebase questions, first run `graphify query "<question>"` when `graphify-out/graph.json`
  exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for
  focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or
  raw grep output.
- If the `graphify` command is missing, install it with `pip install graphifyy` and continue; if
  that is not possible, say so and fall back to grep.
- Dirty `graphify-out/` files are expected after hooks or incremental updates; dirty graph files
  are not a reason to skip graphify. Only skip graphify if the task is about stale or incorrect
  graph output, or the user explicitly says not to use it.
- If `graphify-out/wiki/index.md` exists, use it for broad navigation instead of raw source browsing.
- Read `graphify-out/GRAPH_REPORT.md` only for broad architecture review or when
  query/path/explain do not surface enough context.
- After code changes, the orchestrator runs `graphify update .` once, in `/handoff` (AST-only, no
  API cost). Subagents never run it.

## 6. Environment notes

- Cloud sessions for this repository use the `signal-generator` environment (PlatformIO and
  Espressif download hosts allowed; its setup script installs `graphify` and PlatformIO).
- In cloud sessions PlatformIO's platform package uses its own certificate bundle. If a toolchain
  download fails with a certificate error, follow `tools/cloud/README.md`.
