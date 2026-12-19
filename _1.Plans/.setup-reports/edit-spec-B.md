# Edit spec B: AGENTS.md, orchestrate-cycle skill, bench README, plan files (Session A, Phase 2)

Apply every item. OLD text must match exactly once in the file (use the Edit tool, exact match).
Do not change anything not listed. If an OLD text is not found, or found more than once, skip that
item and record it as NOT APPLIED with the reason.

---

## B1 `AGENTS.md`

B1.1 OLD:
~~~
Single source of rules for every coding agent in this repository.
~~~
NEW:
~~~
Architecture, verification and graphify rules for every coding agent in this repository. Process
rules (git, dispatch, reporting, handoff) live in `CLAUDE.md`, which imports this file.
~~~

B1.2 OLD:
~~~
- Work is delivered in cycles using the `orchestrate-cycle` skill. The main session orchestrates
  and does not implement.
- Subagents live in `.claude/agents/`; skills in `.claude/skills/`. Roster and rationale:
  `_1.Plans/10.Subagent-Roster_report.md`.
- When dispatching a subagent, do **not** pass a model override; the agent file sets its model.
- Every agent edits only its own territory (ownership map in `orchestrate-cycle`).
- Agents return the compact JSON report, not source code, to the orchestrator.
~~~
NEW:
~~~
- Work is delivered in cycles using the `orchestrate-cycle` skill.
- Subagents live in `.claude/agents/` (each file sets its model); skills in `.claude/skills/`.
  Original roster rationale: `_1.Plans/10.Subagent-Roster_report.md`.
- Every agent edits only its own territory (ownership map in `orchestrate-cycle`).
- Orchestrator protocol, dispatch, report files and handback format: `CLAUDE.md`.
~~~

B1.3 OLD:
~~~
- A loop that does not exist yet or could not run is reported as **NOT-RUN with the reason**. It
  is never reported or implied as passed.
- Never skip, disable or loosen a test or check to get a pass.
~~~
NEW:
~~~
- NOT-RUN reporting and the never-loosen-a-test rule: `CLAUDE.md`, Standing rules 3 and 4.
~~~

B1.4 OLD:
~~~
- Check framework APIs against vendored source or the `espressif-docs` MCP server, not memory.
~~~
NEW:
~~~
- Framework API checks: `CLAUDE.md`, Standing rules 7 (which sources: `esp-idf-rules` skill).
~~~

B1.5 OLD:
~~~
Do not modify without an explicit instruction from the user: `boards/*/` pin tables and display
init sequences once verified on hardware, partition tables, and anything under
`managed_components/` or `.pio/`.
~~~
NEW:
~~~
Listed in `CLAUDE.md`, Standing rules 6.
~~~

B1.6 OLD:
~~~
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
~~~
NEW:
~~~
- After code changes, the orchestrator runs `graphify update .` once, in `/handoff` (AST-only, no
  API cost). Subagents never run it.
~~~

## B2 `.claude/skills/orchestrate-cycle/SKILL.md`

B2.1 OLD:
~~~
Agent reports go under `_1.Plans/.cycle<N>-reports/` and use the exact top-level
keys `status`, `edits`, `interfaces_consumed`, `deviations`, `risks`, and
`verification`.
~~~
NEW:
~~~
Agent reports go under `_1.Plans/.cycle<N>-reports/<agent>-<task>.md`, with the
contents and the handback format in `CLAUDE.md` "Agent rules".
~~~

B2.2 OLD:
~~~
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
~~~
NEW:
~~~
Defined in `.claude/agents/`; each file sets its model. Dispatch by name with no
model override (`CLAUDE.md`, Standing rules 2).

| Agent | Use for |
|---|---|
| `scout` | Lookups: where is X, what depends on Y |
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
~~~

B2.3 OLD:
~~~
1. Read the user requirement, `AGENTS.md`, the master plan, the latest
   plan/outcome pair, and the working tree state.
~~~
NEW:
~~~
1. Run `/start-cycle`: it reads `_1.Plans/HANDOFF.md`, checks the working tree and
   reads only the files under "Read first". Facts beyond that come from the `scout`.
~~~

B2.4 OLD:
~~~
Then run at least three `refuter` agents in parallel, each with a different
lens from the `refute-lenses` skill, chosen for what the cycle touches.
~~~
NEW:
~~~
Then run three `refuter` agents as one wave, each with one lens from the
`refute-lenses` skill (chosen for what the cycle touches) and an exact file list.
~~~

B2.5 OLD:
~~~
contracts from disk, edit only their assigned files, and return the compact JSON
report rather than source in chat.
~~~
NEW:
~~~
contracts from disk, edit only their assigned files, and hand back per `CLAUDE.md`
"Agent rules". Agents that build or run a loop share one build slot
(`CLAUDE.md`, Agent rules 2).
~~~

B2.6 OLD:
~~~
The orchestrator performs:

1. hunk-by-hunk diff review against ownership and the plan's acceptance criteria;
2. `tools/run_pipeline.sh --all` via `build-runner`;
3. forbidden-dependency scan: no framework include in `core/`, no board macro in
   `core/` or UI screens, no GPIO number outside a board file;
4. RAM, flash and task-stack figures against the plan's budget;
5. `refuter` passes on the diff, lenses chosen for what changed.
~~~
NEW:
~~~
The orchestrator dispatches these (it does not read the diff itself):

1. an ownership check by `scout`: `git diff --stat` against the ownership map;
2. `tools/run_pipeline.sh --all` via `build-runner`;
3. forbidden-dependency scan by `scout`: no framework include in `core/`, no board
   macro in `core/` or UI screens, no GPIO number outside a board file;
4. RAM, flash and task-stack figures against the plan's budget, from the
   build-runner report;
5. `refuter` passes, one lens each with an exact file list, lenses chosen for what
   changed.
~~~

B2.7 OLD:
~~~
A loop that does not exist yet or cannot run is reported as NOT-RUN with the
reason. It is never reported as passed.
~~~
NEW:
~~~
NOT-RUN reporting: `CLAUDE.md`, Standing rules 3.
~~~

B2.8 OLD:
~~~
Finish with `graphify update .`. Do not commit unless the user asks or the
session's standing instructions require it.
~~~
NEW:
~~~
Finish with `/handoff`: it commits the cycle, runs `graphify update .` once and
writes the handoff (`CLAUDE.md`, Standing rules 1).
~~~

B2.9 OLD:
~~~
- Framework APIs are checked against vendored source or the `espressif-docs`
  MCP server, never recalled from memory.
~~~
NEW:
~~~
- Framework APIs are checked per `CLAUDE.md`, Standing rules 7.

## Cycle practice

- Run diff-stage refuters every cycle on code with no native test seam (serial
  CLI, `main` wiring).
- Use mutation checks on new logic; a surviving mutant usually means a missing
  boundary test.
- Budget flash and RAM with real headroom when planning a cycle.
~~~

## B3 `tools/bench/README.md` (append a section after the last line)

OLD (the last line of the file; it starts with this text and is unique):
~~~
- **Low-pass:** PicoScope 7's per-channel low-pass filter once made the crank look sinusoidal at high RPM. SDK captures do not apply it.
~~~
NEW (the same line, then the new section):
~~~
- **Low-pass:** PicoScope 7's per-channel low-pass filter once made the crank look sinusoidal at high RPM. SDK captures do not apply it.

## Bench rules

The serial-session and scope rules above apply (one persistent session, whole lines only, stop the
session before flashing, close PicoScope 7 first). In addition:

- Measurement verdicts come from the analysis tools (`tools/capture/`), never from a screenshot.
- Before bench work, record the user's saved device settings; restore them afterwards.
- Before a timing capture, confirm the generator state over serial (running, sweep off).
- Raw captures and firmware images stay local; commit only reports and logs. Never force-add
  ignored files.
- Redact secrets (for example the SoftAP password) from serial logs before committing.
~~~
If the OLD line does not match exactly (it may differ in a character), do not guess: record B3 as
NOT APPLIED and quote the actual last line (`tail -1 tools/bench/README.md`) in the report.

## B4 `_1.Plans/11.Master-Execution_plan.md` (section 7 only)

OLD:
~~~
1. Follow `AGENTS.md` and the `orchestrate-cycle` skill.
2. One phase (or a bounded part of one) per cycle; write the plan/outcome pair.
3. Stop at every gate marked "user" or "bench" and hand over: what changed, how to flash, exactly
   what to check or capture. From Phase 2 on, a hand-over contains firmware and a check-list
   for **both** boards (JC4827W543 first, then the Waveshare P4), with the same checks and the
   same PicoScope captures on each, so the user tests them in one bench session. Do not start the
   next phase's hardware-dependent work until the user reports back.
4. Record what could not be verified. Never describe a NOT-RUN loop or a deferred bench check as
   passed.
5. Open questions go to the user once, grouped; work that does not depend on the answer continues.
~~~
NEW:
~~~
The user's standing rules (gates, honest results, grouped questions, git) live in `CLAUDE.md`,
"Standing rules". Project-specific additions:

1. Follow `CLAUDE.md`, `AGENTS.md` and the `orchestrate-cycle` skill.
2. One phase (or a bounded part of one) per cycle; write the plan/outcome pair.
3. From Phase 2 on, a gate hand-over contains firmware and a check-list for **both** boards
   (JC4827W543 first, then the Waveshare P4), with the same checks and the same PicoScope captures
   on each, so the user tests them in one bench session.
~~~

## B5 `_1.Plans/10.Subagent-Roster_report.md` (status line only)

OLD:
~~~
> **Status:** specification only. No agent or skill files have been created yet.
~~~
NEW:
~~~
> **Status:** superseded for models and process by `.claude/agents/` and `CLAUDE.md`
> (2026-12-19); kept as the original rationale.
~~~

---

Totals: 18 edits (B1.1 to B1.6, B2.1 to B2.9, B3, B4, B5).
