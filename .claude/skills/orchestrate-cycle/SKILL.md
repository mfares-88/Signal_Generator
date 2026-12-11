---
name: orchestrate-cycle
description: >-
  Run a complete research, contract, implementation, verification, and
  documentation cycle for the ESP32-S3 signal generator. Triggered by
  /orchestrate-cycle or an explicit request to run the established cycle.
---

# Orchestrate Cycle

Coordinate the work; do not become the primary implementer. A cycle is complete
only when its plan and outcome artifacts exist, firmware and Android are green
together, adversarial findings are reconciled, and the knowledge graph is
current.

## Artifacts

Choose the next leading integer under `_1.Plans/` (excluding archived files).
Use one kebab name for both artifacts:

- `_1.Plans/<N>.<Name>_plan.md`
- `_2.Outcomes/<N>.<Name>_outcome.md`

Agent reports go under `_1.Plans/.cycle<N>-reports/` and use the exact top-level
keys `status`, `edits`, `interfaces_consumed`, `deviations`, `risks`, and
`verification`.

## Current ownership map

Assign every edited file to exactly one package. Keep concurrent territories
disjoint.

| Package | Territory |
|---|---|
| Contract spine | `lib/contracts/`, shared fixtures, protocol examples |
| Generator | `lib/ckp_gen/` |
| Patterns/capture | `lib/patterns/`, `lib/ckp_capture/` |
| Sweep/storage | `lib/sweep/`, `lib/storage/`, partitions and storage build settings |
| DSL | `lib/dsl/` |
| Firmware integration | `lib/application/`, `src/main.cpp` |
| LVGL | `lib/ui_lvgl/ui_lvgl.{h,cpp}` |
| Firmware protocol | `lib/protocol_v2/`, `lib/wifi_link/`, `lib/ui_lvgl/serial_cli.{h,cpp}` |
| Android core | Android data, network, repository, document, and DSL packages |
| Android UI | Android screens, navigation, view models, and resources |
| Verification/docs | disjoint firmware tests, Android tests, and active documentation |

Only the firmware integration owner may edit `src/main.cpp`. A shared interface
change is a sequential gate: its owner lands it first, the orchestrator freezes
it, then dependents start. Later interface edits require explicit approval and
notification to every dependent owner.

## Phase 0 — Intake

1. Read the user requirements, current `AGENTS.md`, latest plan/outcome, working
   tree state, and relevant Graphify query results.
2. Compute the cycle number and artifact name.
3. Ask only for a choice that materially changes the requested outcome.
4. Map requirements to territories and declare all shared-interface gates.

## Phase 1 — Plan

Run parallel research agents for the affected domains. Each returns structured
JSON with findings, file references, proposed changes, risks, and open
questions.

After the research barrier, use one synthesis agent to draft:

- context and invariant baseline;
- decisions and exact contracts;
- ordered gates and parallel waves;
- exclusive file ownership;
- executable acceptance tests;
- RAM/flash/task budgets;
- migration and rollback behavior;
- out-of-scope items and complete file manifest.

Then run at least three independent refuters. Use distinct lenses such as:

- ownership, races, ISR and memory safety;
- NVS/LittleFS atomicity and migration;
- firmware/Android protocol parity and reconnect behavior;
- UI/domain-boundary parity and feature-removal completeness.

Reconcile every critical or major issue into the plan before writing it.

## Phase 2 — Contract gate

When shared contracts change, a dedicated sequential owner creates only the
contract headers, wire specification, and cross-language fixtures. Freeze:

- pattern IDs, metadata, views, owners, and handles;
- commands, payload schemas, results, errors, and immutable snapshots;
- sweep and storage values;
- adapter ports;
- hello/command/result/snapshot/list wire frames and limits.

Run native contract and fixture tests. Record hashes of immutable artifacts.
Dependent implementation starts only after this gate is green.

## Phase 3 — Implementation

Dispatch one agent per disjoint package. Agents read the plan and frozen
contracts from disk, edit only their assigned files, and return a compact JSON
report rather than source in chat.

Use barriers:

1. core domain packages;
2. core signature/build gate;
3. application and presentation/transport adapters;
4. firmware and Android integration gate;
5. tests and active documentation.

Build agents may repair mechanical compile failures only. Contract redesign goes
back through the contract owner and dependent notification.

## Phase 4 — Adversarial verification

The orchestrator performs:

1. hunk-by-hunk diff review against ownership and plan acceptance criteria;
2. clean `pio run -e esp32-s3-n4r8`;
3. `./gradlew testDebugUnitTest assembleDebug` from `android/`;
4. focused native and fixture suites;
5. forbidden dependency, stale path, raw transport text, and feature-removal
   scans;
6. RAM, flash, heap, payload, result, list, and task-stack reporting;
7. read-only audits for races, ISR safety, storage recovery, protocol parity,
   sweep regression, and UI behavior.

Route defects back to the original file owner, then rerun both integration
builds and affected tests. Never accept a mixed protocol generation.

Hardware-only checks are recorded explicitly in the cycle bench guide; they are
not reported as passed until observed.

## Phase 5 — Outcome

Write the matching outcome with:

- verdict per requirement;
- implementation summary with file references;
- build/test commands and actual results;
- RAM/flash figures and audit findings;
- migration/recovery result;
- deferred hardware checklist;
- deviations and follow-ups;
- complete files-touched manifest.

Finish with `graphify update .` and query the resulting graph for the changed
boundaries. Do not commit unless the user asks.

## Execution fallback

Prefer the dynamic workflow facility when available. If it is unavailable,
reproduce the same parallel agents, sequential contract gate, barriers,
structured reports, and refuter passes with the collaboration tools. Never
collapse a mandated multi-agent cycle into one serial implementer.

## Quality constraints

- Commands and results are copied values; no borrowed pointer crosses a queue.
- Adapters depend on ports and copied snapshots, not domain implementations.
- Serial carries protocol bytes only.
- Source text is canonical; generated caches are disposable.
- Persistent replacement is atomic and quota-aware.
- Sweep OFF, LINEAR, LOG, and WAYPOINT remain independently verified.
- Hot paths have bounded work and no unbounded allocation.
- Framework APIs are checked against the vendored versions under `.pio/libdeps/`.
