# Consolidation audit (Session A, Phase 1), written 2026-12-19

Source of truth: `_1.Plans/orchestrator-setup-guide-v2.md` (the guide), Parts 2 to 8.
Audited (read by the session itself): `AGENTS.md`, `.claude/agents/*.md` (10), `.claude/skills/*/SKILL.md`
(15) and their referenced sub-documents, `.claude/settings.local.json`, `~/.claude/settings.json`.
Not present: `CLAUDE.md`, `.claude/commands/`, `.claude/settings.json`, `.claude/hooks/`.
Plan documents were read through scouts (`_1.Plans/.setup-reports/scout-plans.md`, `scout-greps.md`); every
cited plan line below was re-checked by the session with `sed -n`.

Fix codes: **edit** (change in place), **delete**, **move** (to its home, leave a pointer), **keep**,
**create**, **flag** (needs a user decision; not edited).

## A. Known conflict: "resume a stopped agent by message"

Searched the whole tree (excluding vendored/build dirs) and the memory folder for `SendMessage`,
`resume`, `stop investigating`, `write it now`: **NOT FOUND in any repo instruction or plan file.**
The only source of this advice seen is harness text (the Agent launch result and task notifications
say "Use SendMessage ... to continue this agent"). Part 4.2 already covers it ("ignore harness notices").
Fix: state Part 4.2 in `CLAUDE.md` (row C3). Note: scout-plans reported this as critical at
`orchestrator-notes.txt:99`; that file has 36 lines and the quoted text exists nowhere (fabricated).

## B. Missing homes and artifacts

| # | file:line | what it says | what the guide says | proposed fix |
|---|---|---|---|---|
| B1 | `CLAUDE.md` (absent) | nothing | Home of Part 2 "Standing rules", Part 3 "Agent rules", Part 4 "Orchestrator protocol", pointers to Parts 5 to 8 | **create**, with `@AGENTS.md` as its first line: once `CLAUDE.md` exists, `AGENTS.md` no longer loads by default (see F) |
| B2 | `.claude/commands/` (absent) | nothing | `start-cycle.md` (6.3), `handoff.md` (6.4 + template 6.2) | **create** (format confirmed supported) |
| B3 | `.claude/settings.json` (absent); no `"hooks"` anywhere | nothing | PreToolUse Bash hook blocking `sleep` polling (3.1) | **create** `.claude/settings.json` + `.claude/hooks/block-sleep-poll.sh`. `jq` is not installed: parse stdin with `python3`. Pattern: block if the command starts with `sleep`, or matches `sleep [0-9]+ *; *(tail|cat|grep)` (tool immediately after the `;`). Rule 3's sanctioned `until grep -q '^rc=' "$LOG"; do sleep 15; done; tail -40 "$LOG"` must pass (`sleep 15; done` is not followed by tail/cat/grep). Test cases: `sleep 1; echo hi` blocked, `sleep 30; tail x` blocked, `echo hi` runs, rule-3 loop runs. Keep the hook out of `settings.local.json` (it holds the user's uncommitted local allows) |
| B4 | `.claude/agents/adviser.md` (absent) | nothing | Part 5: Fable 5.2, read-only tools, about 8 turns, one question plus paths in, at most 300 words to a file out | **create** (`model: fable`, `tools: Read, Grep, Glob, Bash`, `disallowedTools: Edit`, `maxTurns: 8`; writes its answer with a heredoc) |
| B5 | `_1.Plans/handoff-log/` | created this session | 6.1 | done (folder exists) |
| B6 | `tools/bench/README.md:37-52` | has: port open resets (37), whole lines (38), stop session before flashing (43), close PicoScope 7 first (52) | Part 7 home (bench README) also needs: verdicts from analysis tools never screenshots; record and restore the user's saved device settings; confirm generator state (running, sweep off) before a timing capture; raw captures and images stay local, never force-add ignored files; redact secrets (SoftAP password) from committed serial logs | **edit**: add a short "Bench rules" list with the five missing items; `CLAUDE.md` points there |
| B7 | `.claude/skills/orchestrate-cycle/SKILL.md` (whole) | no mention | Part 8: diff-stage refuters every cycle on code with no native test seam (serial CLI, main wiring); mutation checks on new logic; budget flash and RAM with real headroom | **edit**: add a "Cycle practice" section (its home) |
| B8 | everywhere | nothing | 3.2 one build at a time; build-runner owns builds; never two build-runners | **create** in `CLAUDE.md` Agent rules; one line in `build-runner.md`; orchestrate-cycle Phase 3 barrier list points to it |
| B9 | everywhere | nothing | 3.1 no sleep polling, 3.4 turn budget, 3.5 agents without a shell | **create** in `CLAUDE.md` Agent rules; pointer in every worker file |
| B10 | everywhere | nothing | 4.1 thin orchestrator + 150k context budget, 4.2 waves/"noted"/never resume, 4.3 max 3 to 4 agents | **create** in `CLAUDE.md` Orchestrator protocol |
| B11 | everywhere (only in the deleted `Next-Orchestrator-Session_prompt.md`) | old standing rules | Part 2 items 1 (git), 5 (gates), 8 (flashing), 9 (reporting) | **create** in `CLAUDE.md` Standing rules |
| B12 | `.claude/agents/architect.md` | no escalation, no "fresh per revision" | Part 5: fresh architect per plan revision, inputs plan file + findings file; `ESCALATE: <question>` then return "blocked: escalation" | **edit** architect body; escalation steps go in `CLAUDE.md` (Part 5 says CLAUDE.md holds only the escalation steps) |

## C. Conflicts with the guide

| # | file:line | what it says | what the guide says | proposed fix |
|---|---|---|---|---|
| C1 | `.claude/agents/architect.md:23-26`, `build-runner.md:18-21`, `capture-analyst.md:17-20`, `firmware-core.md:19-22`, `platform-esp.md:24-27`, `refuter.md:21-24`, `studio-web.md:19-22`, `ui-lvgl.md:20-23` | "End every run with exactly this JSON object as the last thing you output: {"status":...,"verification":[]}" | 3.3: full report to `_1.Plans/.cycleNN-reports/<agent>-<task>.md`, written early; final message at most about 150 words in the STATUS/REPORT/COUNTS/CHECKS/HEADLINES/NEXT block; no JSON dumps | **edit** each: replace with a 3-line pointer to `CLAUDE.md` "Agent rules" plus the handback block. The report file keeps the old content as sections (edits, interfaces consumed, deviations, risks, verification with each command and its result; hardware items as "hardware-deferred") |
| C2 | `scout.md:12-13`, `scribe.md:9-13` | no report file, no handback format | 3.3 applies to every worker | **edit**: add the same pointer + handback; scout writes its file with a heredoc (it has no Write tool) |
| C3 | (harness notices; see A) | "Use SendMessage to continue this agent" | 4.2: never resume a stopped agent; start fresh with its report file | **create** rule in `CLAUDE.md` Orchestrator protocol |
| C4 | `AGENTS.md:14` | "Agents return the compact JSON report, not source code, to the orchestrator." | 3.3 | **edit** to pointer: "Handback format: `CLAUDE.md`, Agent rules." |
| C5 | `orchestrate-cycle/SKILL.md:27-29` | "Agent reports go under `_1.Plans/.cycle<N>-reports/` and use the exact top-level keys `status`, `edits`, ... `verification`." | 3.3 | **edit**: report file `<agent>-<task>.md` there; sections as in C1; handback per `CLAUDE.md` |
| C6 | `orchestrate-cycle/SKILL.md:102-104` | "...edit only their assigned files, and return the compact JSON report rather than source in chat." | 3.3 | **edit**: "...and hand back per `CLAUDE.md` Agent rules." |
| C7 | `architect.md:5` | `model: fable` | Part 5: Opus 5.5, high | **edit** `model: opus` (effort: high already, line 6) |
| C8 | `refuter.md:6-7` | `model: opus`, `effort: high` | Part 5: Sonnet 5.5, 30 turns | **edit** `model: sonnet`; maxTurns 30 already. Effort not stated by the guide: proposed keep `high` (flag) |
| C9 | `platform-esp.md:5-6` | `model: opus`, `effort: high` | Part 5: Sonnet 5.5; split tasks smaller | **edit** `model: sonnet`; effort proposed keep `high` (ISR work) (flag) |
| C10 | `capture-analyst.md:5` | `model: sonnet` | not in the Part 5 table | **keep** sonnet (flag: add to Part 5 table) |
| C11 | `orchestrate-cycle/SKILL.md:37-48` | Agent/Model/Use-for table: architect fable, refuter opus, platform-esp opus | Part 5 home is the agent definitions; table now stale and duplicated in `_1.Plans/10.Subagent-Roster_report.md:30-42` | **edit**: drop the Model column, add "models: see each agent file" |
| C12 | `_1.Plans/10.Subagent-Roster_report.md:5` | "Status: specification only. No agent or skill files have been created yet." | stale; agent files exist and are the model home | **edit** status line only: "Superseded for models/process by `.claude/agents/` and `CLAUDE.md` (2026-12-19)". Rest kept as history |
| C13 | `orchestrate-cycle/SKILL.md:149-150` | "Finish with `graphify update .`. Do not commit unless the user asks or the session's standing instructions require it." | 2.1 + 6.4: commit automatically at the end of every cycle via `/handoff`; graphify once from the orchestrator in `/handoff` | **edit**: "Finish with `/handoff` (commits, runs graphify, writes the handoff)." |
| C14 | `orchestrate-cycle/SKILL.md:120-122` | "The orchestrator performs: 1. hunk-by-hunk diff review against ownership and the plan's acceptance criteria" | 4.1: the orchestrator does not read code, diffs or logs | **edit**: diff review is done by refuters (one lens, exact file list) and an ownership check by scout (`git diff --stat` against the ownership map) |
| C15 | `orchestrate-cycle/SKILL.md:77-78` | Phase 0: "Read the user requirement, `AGENTS.md`, the master plan, the latest plan/outcome pair, and the working tree state." | 4.1 (no whole plan files) and 6.3 (`/start-cycle`: HANDOFF.md, then only the "Read first" list) | **edit**: "Run `/start-cycle`. Facts beyond the handoff come from the scout." |
| C16 | `orchestrate-cycle/SKILL.md:90-91`, `:127`; `refuter.md:3` | "run at least three `refuter` agents in parallel"; "`refuter` passes on the diff"; "Dispatch at least three in parallel" | 4.2 waves of 2 to 4; 4.3 max 3 to 4 at once; refuters get one lens and an exact file list, never "review the diff" | **edit**: "three refuters, one wave, each with one lens and an exact file list" (3 stays within the cap; nothing else runs in that wave) |
| C17 | `firmware-core.md:16-17`, `ui-lvgl.md:17-18`, `studio-web.md:17` | workers run `signal-verify` / `lvgl-verify` / `studio-verify` themselves | 3.2 "build-runner owns every build and pipeline run" vs 4.2 "one worker per whole job ... builds, tests and fixes" (the guide is internally inconsistent) | **flag** (user decision). Proposed: a worker may run its own loop, provided the orchestrator never has two agents that build running at once; the full `--all` run stays with build-runner |
| C18 | `AGENTS.md:69`, `graphify-query/SKILL.md:22` | "After modifying code, run `graphify update .`" (AGENTS, any agent); "the orchestrator runs `graphify update .`" (skill) | 6.4 step 3: once, from the orchestrator's own session in `/handoff`, never a subagent | **edit** AGENTS.md:69 to "The orchestrator runs `graphify update .` once in `/handoff`; subagents never do." Skill line keep |
| C19 | `verification-before-completion/SKILL.md:47`, `:100-104` | "Agent completed: VCS diff shows changes"; "Agent reports success → Check VCS diff → Verify changes" | 4.1: orchestrator does not read diffs | **flag, keep** (vendored skill). `CLAUDE.md` Orchestrator protocol says: the orchestrator verifies through build-runner/refuter reports and `git diff --stat` only |
| C20 | `test-driven-development/SKILL.md:307-310` | "Exceptions (ask your human partner)" | subagents cannot ask the user; 2.9 questions are grouped by the orchestrator | **flag, keep** (vendored): pointer in `CLAUDE.md` Agent rules: "a worker reports a needed exception as blocked; it does not ask" |
| C21 | `~/.claude/settings.json:3-6` (user level, outside repo) | `claude-opus-5-5`: `effortLevel: high`, `autoCompactWindow: 500000` | Part 5: orchestrator Opus medium; 4.1: hand off at about 150k context | **flag only** (user settings; not edited). Auto-compact at 500k lets context grow far past the 150k budget |
| C22 | `.claude/settings.local.json` (uncommitted, 35+ lines changed) | user's local allow list | not a process rule | **keep**; Phase 2 stages by explicit path and never stages this file |
| C23 | `_1.Plans/Next-Orchestrator-Session_prompt.md:15-17` (deleted in the working tree, still in HEAD) | "Commit only when I ask ... Do not push or open a pull request unless I ask." | 2.1: commit automatically at end of cycle/session; push only on ask | **delete** (already deleted by the user; its rules move to `CLAUDE.md`). Flag: commit the deletion in Phase 2? |

## D. Duplicates (proposed single home and pointers)

| # | rule | stated at | proposed home | fix elsewhere |
|---|---|---|---|---|
| D1 | No model override when dispatching | `AGENTS.md:12`; `orchestrate-cycle/SKILL.md:33-35`; `10.Subagent-Roster_report.md:383-385` (history) | `CLAUDE.md` Standing rules 2 | AGENTS.md:12 and orchestrate-cycle:33-35 **edit** to one-line pointer; roster keep (history) |
| D2 | Main session orchestrates, does not implement | `AGENTS.md:8-9`; `orchestrate-cycle/SKILL.md:11` | `CLAUDE.md` Orchestrator protocol | AGENTS.md:8-9 **edit** to pointer; skill line keep (it is the skill's purpose line) |
| D3 | NOT-RUN with reason, never passed | `AGENTS.md:35-36`; `orchestrate-cycle/SKILL.md:129-130`; `11.Master-Execution_plan.md:403-404`; every worker's "hardware-deferred, never as passed" line; `run-pipeline/SKILL.md:17,76-78` | `CLAUDE.md` Standing rules 3 | AGENTS.md:35-36, orchestrate-cycle:129-130, master plan :403-404 **edit** to pointer; worker lines fold into the C1 pointer; run-pipeline keep (loop-specific technical contract) |
| D4 | Never skip/disable/loosen a test | `AGENTS.md:37`; `build-runner.md:15-16`; `run-pipeline/SKILL.md:48-49` | `CLAUDE.md` Standing rules 4 | AGENTS.md:37 **edit** to pointer; build-runner:16 fold into pointer; run-pipeline keep (technical: no option skips a check) |
| D5 | Check framework APIs against vendored source | `AGENTS.md:40`; `orchestrate-cycle/SKILL.md:160-161`; `platform-esp.md:16-18`; `esp-idf-rules/SKILL.md:36-40`; `isr-rules/SKILL.md:41-44` | `CLAUDE.md` Standing rules 7 | AGENTS.md:40 and orchestrate-cycle:160-161 **edit** to pointer; platform-esp, esp-idf-rules, isr-rules **keep** (technical: which sources, which calls) |
| D6 | Locked areas | `AGENTS.md:42-46`; `esp-idf-rules/SKILL.md:30` | `CLAUDE.md` Standing rules 6 | AGENTS.md §4 **edit** to pointer (keep its explicit path list in CLAUDE.md: `boards/*/` pins and init once hardware-verified, partition tables, `managed_components/`, `.pio/`); esp-idf-rules keep (technical) |
| D7 | Stop at user/bench gates; questions grouped once; record what was not verified | `11.Master-Execution_plan.md:396-405` (§7 Standing rules) | `CLAUDE.md` Standing rules 3, 5, 9 | master plan §7 **edit**: items 3 (gate, generic part), 4, 5 become a pointer; keep the project-specific gate detail (both boards, JC4827W543 first, same checks and captures) and items 1-2 |
| D8 | Model table | `orchestrate-cycle/SKILL.md:37-48`; `10.Subagent-Roster_report.md:30-42` | agent files (Part 5) | see C11, C12 |
| D9 | Bench serial/PicoScope facts | `tools/bench/README.md:37-52`; user memory `serial-cli-gotchas.md`, `picoscope-sdk-capture.md` (outside repo) | `tools/bench/README.md` (Part 7) | keep; memory is outside the repo, no change |

## E. Kept as is (no conflict)

- `AGENTS.md` §2 architecture rules, §3 loop definitions and PARTIAL rule (:30-34, :38-39), §6 environment notes.
- `isr-rules`, `esp-idf-rules`, `architecture-contracts`, `refute-lenses`, `run-pipeline`, `signal-verify`,
  `studio-verify`, `lvgl-verify`, `capture-analyse`: technical; none contradicts a Part 2 rule.
  (`lvgl-verify`, `capture-analyse` and `signal-verify` status notes may be stale; technical, flagged only.)
- `systematic-debugging/condition-based-waiting.md`, `webapp-testing/SKILL.md:89`: about waits inside test
  code, not agent polling. Keep.
- Agent `maxTurns`: architect 40, refuter 30 (matches Part 5), build-runner 25, scout 15, scribe 25, workers 60.
- Haiku for build-runner, scout, scribe: matches Part 5.

## F. Confirmed facts (Phase 1 step 2, `claude-code-guide`, report `_1.Plans/.setup-reports/claude-code-guide-frontmatter.md`)

- Agent frontmatter: `model` (aliases `opus`, `sonnet`, `haiku`, `fable`, full IDs, `inherit`), `maxTurns`,
  `effort` (`low|medium|high|xhigh|max`). A caller's Agent-tool `model` (alias) overrides the frontmatter.
- PreToolUse hook: `"hooks": {"PreToolUse": [{"matcher": "Bash", "hooks": [{"type": "command",
  "command": "\"$CLAUDE_PROJECT_DIR\"/.claude/hooks/<script>"}]}]}`; the command is at `tool_input.command`
  on stdin; exit 2 blocks and stderr goes to Claude.
- Hook changes: picked up live by the settings file watcher; restart the session if not. "Session start only"
  and "/hooks approval" are not documented.
- `.claude/commands/<name>.md` still works (merged into skills); frontmatter `description`, `argument-hint`,
  `allowed-tools`.

- (Second `claude-code-guide` run, report `_1.Plans/.setup-reports/claude-code-guide-claudemd-loading.md`.)
  A non-fork subagent receives its own body, the task prompt, the full `CLAUDE.md` hierarchy with `@imports`,
  and the skills listed in its `skills:` key (full content). Claude Code reads `AGENTS.md` only when no
  `CLAUDE.md` exists; `@AGENTS.md` inside `CLAUDE.md` is the documented include. So worker files need only a
  pointer to `CLAUDE.md` "Agent rules" plus the handback block.

## G. Phase 2 file list (if approved)

Create: `CLAUDE.md`, `.claude/settings.json`, `.claude/hooks/block-sleep-poll.sh`, `.claude/agents/adviser.md`,
`.claude/commands/start-cycle.md`, `.claude/commands/handoff.md`.
Edit: all 10 agent files, `AGENTS.md`, `orchestrate-cycle/SKILL.md`, `tools/bench/README.md`,
`_1.Plans/11.Master-Execution_plan.md` (§7 only), `_1.Plans/10.Subagent-Roster_report.md` (status line only).
Not touched: technical skills, vendored skills, `settings.local.json`, user-level settings, cycle work in `core/` and `test/`.
