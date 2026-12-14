---
name: orchestrate-cycle
description: >-
  Run a complete research, contract, implementation, verification, and
  documentation cycle for the signal generator using the project subagents.
  Triggered by /orchestrate-cycle or an explicit request to run the established cycle.
---

# Orchestrate Cycle

Coordinate the work; do not become the implementer. A cycle is complete only
when its plan and outcome artifacts exist, every applicable verification loop
has run, adversarial findings are reconciled, and the knowledge graph is current.

The roadmap, target layout and phase order are in
`_1.Plans/11.Master-Execution_plan.md`. One cycle normally delivers one phase
(or one clearly bounded part of a phase) from that plan.

## Artifacts

Choose the next leading integer under `_1.Plans/` (excluding archived files).
Use one kebab name for both artifacts:

- `_1.Plans/<N>.<Name>_plan.md`
- `_2.Outcomes/<N>.<Name>_outcome.md`

Agent reports go under `_1.Plans/.cycle<N>-reports/` and use the exact top-level
keys `status`, `edits`, `interfaces_consumed`, `deviations`, `risks`, and
`verification`.

## Agents

Defined in `.claude/agents/`. Dispatch by name. **Do not pass a model override**
when dispatching: a per-call model takes precedence over the agent definition
and defeats the tiering.

| Agent | Model | Use for |
|---|---|---|
| `scout` | haiku | Lookups: where is X, what depends on Y |
| `architect` | fable | Plan synthesis and every contract change |
| `refuter` | opus | Read-only adversarial review, one lens per run |
| `platform-esp` | opus | ESP-IDF platform code, board components, ISR |
| `firmware-core` | sonnet | Portable C++ core and native tests |
| `ui-lvgl` | sonnet | LVGL screens, simulator scenarios |
| `studio-web` | sonnet | Profile Studio web app and Playwright tests |
| `capture-analyst` | sonnet | PicoScope capture analysis |
| `build-runner` | haiku | Run pipeline loops, mechanical compile fixes |
| `scribe` | haiku | Outcome documents and bench guides |

## Ownership map

Assign every edited file to exactly one agent. Keep concurrent territories
disjoint. Paths are the target layout; while a phase is still moving code out of
the legacy `lib/` tree, the plan for that cycle states which legacy files each
agent owns.

| Territory | Owner |
|---|---|
| `contracts/` (protocol.json, schemas, fixtures), port headers, `board.h` | `architect` designs; `firmware-core` lands |
| `core/` and native tests | `firmware-core` |
| `platform/`, `boards/`, `main/`, build files, partitions, sdkconfig | `platform-esp` |
| `adapters/ui_lvgl/`, `sim/lvgl/` scenarios | `ui-lvgl` |
| `adapters/link/`, `adapters/cli/` | `firmware-core` (protocol logic) with `platform-esp` owning the transport drivers |
| `sim/device/` | `firmware-core` |
| `studio/` | `studio-web` |
| `tools/capture/`, `captures/` reports | `capture-analyst` |
| `tools/run_pipeline.sh`, CI-style scripts | `build-runner` maintains; `architect` approves gate changes |
| `_2.Outcomes/`, `_3.User-Verification-Instructions/` | `scribe` |
| `android/` | Deferred until the master plan's final phase; not built or modified in earlier cycles |

A shared interface change is a sequential gate: its owner lands it first, the
orchestrator freezes it, then dependents start. Later interface edits require
explicit approval and notification to every dependent owner.

## Phase 0 - Intake

1. Read the user requirement, `AGENTS.md`, the master plan, the latest
   plan/outcome pair, and the working tree state.
2. Use `scout` (graphify first) for any lookup instead of reading source yourself.
3. Compute the cycle number and artifact name.
4. Ask only for a choice that materially changes the requested outcome.
5. Map requirements to territories and declare all shared-interface gates.

## Phase 1 - Plan

Run `scout` agents in parallel for the affected areas. Then one `architect` run
drafts the plan (see the `architecture-contracts` skill for what a plan must
state).

Then run at least three `refuter` agents in parallel, each with a different
lens from the `refute-lenses` skill, chosen for what the cycle touches.
Reconcile every critical or major finding into the plan before writing it.

## Phase 2 - Contract gate

When shared contracts change, the contract owner creates only the contract
files and cross-language fixtures. Run the native contract and fixture tests.
Dependent implementation starts only after this gate is green.

## Phase 3 - Implementation

Dispatch one agent per disjoint territory. Agents read the plan and frozen
contracts from disk, edit only their assigned files, and return the compact JSON
report rather than source in chat.

Barriers, in order:

1. core packages;
2. core native build and tests (`build-runner`, loop C);
3. platform, boards and adapters;
4. firmware build for every supported board (`build-runner`, loop D);
5. UI and Studio verification (loops A and B) where those loops exist;
6. tests and documentation.

`build-runner` may repair mechanical compile failures only. Contract redesign
goes back through the `architect` and dependent notification.

## Phase 4 - Adversarial verification

The orchestrator performs:

1. hunk-by-hunk diff review against ownership and the plan's acceptance criteria;
2. `tools/run_pipeline.sh --all` via `build-runner`;
3. forbidden-dependency scan: no framework include in `core/`, no board macro in
   `core/` or UI screens, no GPIO number outside a board file;
4. RAM, flash and task-stack figures against the plan's budget;
5. `refuter` passes on the diff, lenses chosen for what changed.

A loop that does not exist yet or cannot run is reported as NOT-RUN with the
reason. It is never reported as passed.

Route defects back to the original file owner, then rerun the affected loops.

Hardware-only checks are recorded in the cycle bench guide; they are not
reported as passed until a capture has been analysed by `capture-analyst`.

## Phase 5 - Outcome

`scribe` writes the matching outcome from the agents' reports, with:

- verdict per requirement;
- implementation summary with file references;
- build/test commands and actual results;
- RAM/flash figures and audit findings;
- deferred hardware checklist;
- deviations and follow-ups;
- complete files-touched manifest.

Finish with `graphify update .`. Do not commit unless the user asks or the
session's standing instructions require it.

## Quality constraints

- Commands and results are copied values; no borrowed pointer crosses a queue.
- Adapters depend on ports and copied snapshots, not domain implementations.
- Profile descriptions are canonical; compiled events are disposable.
- Persistent replacement is atomic and quota-aware.
- Sweep OFF, LINEAR, LOG, and WAYPOINT remain independently verified.
- ISR paths follow the `isr-rules` skill.
- Framework APIs are checked against vendored source or the `espressif-docs`
  MCP server, never recalled from memory.
