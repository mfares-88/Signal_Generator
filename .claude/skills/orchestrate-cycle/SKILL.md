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

Agent reports go under `_1.Plans/.cycle<N>-reports/<agent>-<task>.md`, with the
contents and the handback format in `CLAUDE.md` "Agent rules".

## Agents

Defined in `.claude/agents/`; each file sets its model. Dispatch by name with no
model override (`CLAUDE.md`, Standing rules 2).

| Agent | Use for |
|---|---|
| `scout` | Lookups: where is X, what depends on Y |
| `analyst` | Interpretive reading: transcript mining, rulings and decisions, cross-file reconciliation, report tables and counts |
| `architect` | Plan synthesis and every contract change |
| `adviser` | Escalation only: one question from the architect's `ESCALATE` line |
| `refuter` | Read-only adversarial review, one lens and an exact file list per run |
| `platform-esp` | ESP-IDF platform code, board components, ISR |
| `firmware-core` | Portable C++ core and native tests |
| `ui-lvgl` | LVGL screens, simulator scenarios |
| `studio-web` | Profile Studio web app and Playwright tests |
| `capture-analyst` | PicoScope capture analysis |
| `build-runner` | Run pipeline loops, mechanical compile fixes |
| `scribe` | Outcome documents and bench guides |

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

1. Run `/start-cycle`: it reads `_1.Plans/HANDOFF.md`, checks the working tree and
   reads only the files under "Read first". Facts beyond that come from the `scout`.
2. Use `scout` (graphify first) for any lookup instead of reading source yourself.
3. Compute the cycle number and artifact name.
4. Ask only for a choice that materially changes the requested outcome.
5. Map requirements to territories and declare all shared-interface gates.

## Phase 1 - Plan

Run `scout` agents in parallel for the affected areas. Then one `architect` run
drafts the plan (see the `architecture-contracts` skill for what a plan must
state).

Then run three `refuter` agents as one wave, each with one lens from the
`refute-lenses` skill (chosen for what the cycle touches) and an exact file list.
Reconcile every critical or major finding into the plan before writing it.

## Phase 2 - Contract gate

When shared contracts change, the contract owner creates only the contract
files and cross-language fixtures. Run the native contract and fixture tests.
Dependent implementation starts only after this gate is green.

## Phase 3 - Implementation

Dispatch one agent per disjoint territory. Agents read the plan and frozen
contracts from disk, edit only their assigned files, and hand back per `CLAUDE.md`
"Agent rules". Agents that build or run a loop share one build slot
(`CLAUDE.md`, Agent rules 2).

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

The orchestrator dispatches these (it does not read the diff itself):

1. an ownership check by `scout`: `git diff --stat` against the ownership map;
2. `tools/run_pipeline.sh --all` via `build-runner`;
3. forbidden-dependency scan by `scout`: no framework include in `core/`, no board
   macro in `core/` or UI screens, no GPIO number outside a board file;
4. RAM, flash and task-stack figures against the plan's budget, from the
   build-runner report;
5. `refuter` passes, one lens each with an exact file list, lenses chosen for what
   changed.

NOT-RUN reporting: `CLAUDE.md`, Standing rules 3.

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

Finish with `/handoff`: it commits the cycle, runs `graphify update .` once and
writes the handoff (`CLAUDE.md`, Standing rules 1).

## Quality constraints

- Commands and results are copied values; no borrowed pointer crosses a queue.
- Adapters depend on ports and copied snapshots, not domain implementations.
- Profile descriptions are canonical; compiled events are disposable.
- Persistent replacement is atomic and quota-aware.
- Sweep OFF, LINEAR, LOG, and WAYPOINT remain independently verified.
- ISR paths follow the `isr-rules` skill.
- Framework APIs are checked per `CLAUDE.md`, Standing rules 7.

## Cycle practice

- Run diff-stage refuters every cycle on code with no native test seam (serial
  CLI, `main` wiring).
- Use mutation checks on new logic; a surviving mutant usually means a missing
  boundary test.
- Budget flash and RAM with real headroom when planning a cycle.
