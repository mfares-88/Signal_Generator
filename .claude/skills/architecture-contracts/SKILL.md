---
name: architecture-contracts
description: Rules for designing and changing the shared contracts of this project (layering, ports, protocol, board contract, profile format). Use when planning a cycle or touching anything two packages both depend on.
---

# Architecture contracts

Authoritative design: `_1.Plans/11.Master-Execution_plan.md` (summary) and
`_1.Plans/8.Edge-Engine-Modular-Refactor_proposal.md` (detail).

## Layering - dependencies point inward only

```
adapters/  (ui_lvgl, link, cli)      -> core
platform/<chip>/, boards/<board>/    -> ports -> core
core/                                 -> nothing but the C++ standard library
```

- `core/` contains no Arduino, ESP-IDF, FreeRTOS or LVGL include. Proof: it builds natively.
- No `#ifdef BOARD_*` or chip macro in `core/` or in UI screens. Variation comes from which board
  component is compiled plus the runtime `BoardCaps` struct.
- No virtual call inside an ISR. Ports are task-level APIs.
- Adapters send `Command`s and read `AppState` snapshots. They never call each other.

## The contracts (a change to any of these is a sequential gate)

| Contract | What it fixes |
|---|---|
| Ports | `IPulseEngine`, `IKeyValueStore`, `IRecordStore`, `IClock`, `ILog` |
| Board contract | `board.h` function groups + `BoardCaps` |
| App contract | `Command`, `AppState`, error codes |
| Wire protocol | `contracts/protocol.json`: every verb, field, reply, limit; `hello` capabilities |
| Profile format | JSON schema (interchange) and binary record layout (storage) |
| Signal model | Channel modes `symmetric` / `missing` / `windows`; run types `t` / `m` / `h`; 16-bit binary angle |

## Changing a contract

1. Only the `architect` proposes it; one owner lands it; the orchestrator freezes it.
2. The same change updates: the contract file, the host simulator, the mock backend, the fixtures.
3. Additive changes are preferred. A breaking change bumps the protocol or schema version and
   states the migration.
4. Dependents start only after the contract tests are green.

## Every plan must state

- Invariants that must still hold afterwards.
- Decisions, each with the rejected alternative and why.
- Exclusive file ownership: every edited file belongs to exactly one agent.
- Acceptance tests as commands with expected results.
- RAM and flash budget impact.
- Rollback: how to return to the previous working state.
- What can only be verified on hardware, listed separately.
