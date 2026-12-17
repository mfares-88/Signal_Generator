# Signal Generator — agent rules

Single source of rules for every coding agent in this repository.
Roadmap and target architecture: `_1.Plans/11.Master-Execution_plan.md`.

## 1. How work is run

- Work is delivered in cycles using the `orchestrate-cycle` skill. The main session orchestrates
  and does not implement.
- Subagents live in `.claude/agents/`; skills in `.claude/skills/`. Roster and rationale:
  `_1.Plans/10.Subagent-Roster_report.md`.
- When dispatching a subagent, do **not** pass a model override; the agent file sets its model.
- Every agent edits only its own territory (ownership map in `orchestrate-cycle`).
- Agents return the compact JSON report, not source code, to the orchestrator.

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
- A loop that does not exist yet or could not run is reported as **NOT-RUN with the reason**. It
  is never reported or implied as passed.
- Never skip, disable or loosen a test or check to get a pass.
- Timing, jitter, display and touch behaviour are **hardware-only**. List them as deferred; they
  pass only after a PicoScope capture has been analysed (`capture-analyse`).
- Check framework APIs against vendored source or the `espressif-docs` MCP server, not memory.

## 4. Locked areas

Do not modify without an explicit instruction from the user: `boards/*/` pin tables and display
init sequences once verified on hardware, partition tables, and anything under
`managed_components/` or `.pio/`.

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
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).

## 6. Environment notes

- Cloud sessions for this repository use the `signal-generator` environment (PlatformIO and
  Espressif download hosts allowed; its setup script installs `graphify` and PlatformIO).
- In cloud sessions PlatformIO's platform package uses its own certificate bundle. If a toolchain
  download fails with a certificate error, follow `tools/cloud/README.md`.
