# Signal Generator: lean orchestrator workflow (guide v2, Dec 18, 2026)

This file replaces `orchestrator-setup-guide.md` and `orchestrator-setup-addendum.md`. Delete both
once this file is in `_1.Plans/`.

It is the single source for the target workflow. Parts 1 to 8 define what the framework must say.
Parts 9 and 10 are the two setup sessions that put it in place. Where a Claude Code setting name
is uncertain, confirm it with the `claude-code-guide` agent before editing.

Each rule below has one home in the repo (named in its Part heading). Other files point to that
home instead of restating the rule.

---

## Part 1. Why the 5-hour limit ran out on Dec 17 (background only)

Every API call rereads the calling agent's whole context. At 200k to 600k tokens per call, rereads
dominate cost.

| Driver | Evidence |
|---|---|
| Orchestrator context | About 400 calls, each rereading 190k to 460k tokens (about 104M total). One compaction cut calls from about 376k to about 98k. |
| Subagent polling | 124 `sleep`/`tail` poll calls, each a full-context turn spent waiting. |
| Long resumes | The Fable architect was resumed 5 times at 360k to 608k context, 5 to 8 window points each. The limit was hit on a 608k resume. |
| Turn-limit hits | 15 in the evening (all 10 refuters hit 30 turns), each followed by a "write it now" resume. |
| Wake-ups | 58 of 60 evening task notifications woke the orchestrator at about 300k each. |
| Concurrency | Up to 8 agents at once. Burns the window fast; agents killed by the limit lose their work. |

Subagent figures are estimates (tool uses x average context).

---

## Part 2. Standing rules (home: `CLAUDE.md`, section "Standing rules")

These are the user's rules for every session. They do not change per cycle and never go in
`HANDOFF.md`.

1. **Git:**
   - Commit automatically at the end of every cycle or session, as part of `/handoff` (Part 6.4),
     with the configured git identity and the Claude co-author line. Commit only on the working
     branch.
   - Push to the remote only when the user asks in this session. Their ask covers the next
     `/handoff` only.
   - Never merge into `main`, rebase or force-push onto it, or open or merge a pull request without
     the user's explicit instruction for that merge.
   - Never force-push.
2. **Dispatch:** dispatch subagents by name and never pass a model override. Models are set only in
   agent definitions.
3. **Honest results:** any check, loop or test that does not exist or did not run is reported
   NOT-RUN with the reason, never as passed.
4. **Tests:** never skip, disable or loosen a test or check to get a pass.
5. **Gates:** stop at every gate the plan marks "user" or "bench". Say what changed, how to flash
   each board and exactly what to check. Continue only with work that does not depend on the gate.
6. **Locked areas:** pin tables and init sequences verified on hardware, partition tables, and
   vendored or generated directories change only on the user's explicit instruction.
7. **APIs:** check framework APIs against vendored source or disassembly, never from memory.
8. **Flashing:** never produce a firmware image for flashing, or flash a board, without the user's go.
9. **Reporting:** short, structured, critical. Say what was verified, what was not and what is
   needed from the user. Group questions and ask once, only when they block. No preamble.

Add a rule here only on the user's instruction.

---

## Part 3. Worker rules (home: `CLAUDE.md`, section "Agent rules", plus a short pointer in every worker definition)

### 3.1 No sleep polling
1. **Jobs under about 9 minutes:** run in the foreground in one blocking Bash call with a long
   timeout (Bash maximum 600000 ms):
   ```
   ./tools/run_pipeline.sh --all > "$LOG" 2>&1; echo "rc=$?"; tail -40 "$LOG"
   ```
2. **Longer jobs:** run with `run_in_background: true`, then stop calling tools until the completion
   notice arrives. Never check on a background job in between.
3. **Unavoidable waits:** one call that waits for the end, with the maximum timeout:
   ```
   until grep -q '^rc=' "$LOG"; do sleep 15; done; tail -40 "$LOG"
   ```
4. Never `sleep` to wait for another agent. Agents coordinate through files and the orchestrator.
5. Never end a turn just to say a job is still running.

**Enforcement:** a `PreToolUse` hook on Bash that blocks commands starting with `sleep`, or matching
`sleep [0-9]+ *;` followed by `tail`, `cat` or `grep`, exits with code 2 and prints a message pointing
to rule 1 or 2.

### 3.2 One build at a time
Concurrent PlatformIO runs fail spuriously. The build-runner owns every build and pipeline run, and
the orchestrator never runs two build-runners at once, even inside a wave.

### 3.3 Reports go to files; handbacks stay tiny
Every worker writes its full report to `_1.Plans/.cycleNN-reports/<agent>-<task>.md`, early, and
updates it as it goes. Its final message is at most about 150 words:

```
STATUS: done | partial | blocked
REPORT: <path to report file>
COUNTS: critical N, major N, minor N
CHECKS: <check>: pass | fail | NOT-RUN (<reason>), one per line, at most 5
HEADLINES: <one line per critical or major item>
NEXT: <one line: what the orchestrator should decide>
```

No JSON dumps, file lists or logs in the handback.

### 3.4 Fit the turn budget
Write the report file by about two-thirds of the turn budget. If the scope won't fit, stop and report
"partial" with what is left.

### 3.5 Agents without a shell
If the scribe has no shell, the build-runner or scout writes `git status -s` and `git diff --stat`
to a file and the scribe gets that path. The orchestrator never pastes git output itself.

---

## Part 4. Orchestrator protocol (home: `CLAUDE.md`, section "Orchestrator protocol")

### 4.1 Keep the orchestrator thin
- It plans, dispatches and decides. It does not read code, diffs, logs or whole plan files. For a
  fact it sends the scout or reads at most 40 lines with `sed -n` or `grep`.
- **Context budget:** at about 150k tokens, at the end of every cycle, or when the 5-hour window
  passes about 85%, whichever comes first, it runs `/handoff` (Part 6.4) and stops.
- One short status line per wave, not per agent.

### 4.2 Fewer wake-ups
- **Waves of 2 to 4 agents.** On each notification that isn't the last of the wave, reply "noted"
  with no reads or posts.
- **One worker per whole job.** A worker that builds, tests and fixes wakes the orchestrator once.
- **Refuters** get one lens each and an exact file list, never "review the diff".
- **Never resume a stopped agent.** Turn limit, crash or rate limit: start a fresh agent with its
  report file and the remaining items. Ignore harness notices that say "send the agent a message to
  continue".

### 4.3 Concurrency
At most 3 to 4 agents running at once. No new agent above about 85% of the 5-hour window.

---

## Part 5. Models and escalation (home: the agent definitions; `CLAUDE.md` holds only the escalation steps)

| Role | Model | Notes |
|---|---|---|
| Orchestrator | Opus 5.5, medium | Thin, per Part 4. |
| Architect | Opus 5.5, high | Fresh agent for every plan revision. Inputs: plan file and findings file. |
| Adviser (new) | Fable 5.2, effort unset | Escalation only. Read-only tools, about 8 turns, one question plus file paths or excerpts in, at most 300 words to a file out. |
| Refuters | Sonnet 5.5 | Move back to Opus only if Sonnet misses things. 30 turns. |
| firmware-core, platform-esp, ui-lvgl, studio-web | Sonnet 5.5 | Split platform-esp tasks smaller. |
| build-runner, scout, scribe | Haiku 5.5 | build-runner owns all builds and all waiting on them. |
| analyst (new) | Sonnet 5.5, medium | Interpretive reading: transcripts, rulings, cross-file reconciliation, report tables and counts. Scout keeps greps and git facts. |
| capture-analyst | Sonnet 5.5 | PicoScope capture analysis. |
| editor | Sonnet 5.5 | Applies an edit spec with exact-match edits to the spec's files only. About 15 turns. |

The built-in Claude Code advisor stays off; escalation goes only through the `adviser` agent.

**Escalation:** subagents can't start subagents. The architect writes `ESCALATE: <question>` in its
plan's open-questions section and returns "blocked: escalation". The orchestrator starts the
adviser with that question and excerpt paths, then starts a fresh architect with the adviser's
answer file.

---

## Part 6. Handoff protocol (home: `CLAUDE.md` holds a short pointer; the steps live in the two slash commands)

### 6.1 Files
- `_1.Plans/HANDOFF.md`: the single current handoff, overwritten each time, at most about 150 lines.
- `_1.Plans/handoff-log/YYYY-MM-DD-HHMM-cycleNN.md`: a copy of each handoff.
- `.claude/commands/start-cycle.md`: implements 6.3.
- `.claude/commands/handoff.md`: implements 6.4 with the template in 6.2.

### 6.2 HANDOFF.md template
```
# Handoff: cycle NN, written YYYY-MM-DD HH:MM (Cairo) by session <id>

## Where the code is
- Repo branch: <branch>, HEAD <sha>, pushed: yes/no, dirty files: <list or none>
- Worktrees: <path> on <branch>, HEAD <sha>, dirty: ...

## Cycle goal
<one or two lines>

## Done this cycle
- <item> (commit <sha>, report <path>)

## In progress or interrupted
- <item>: state, partial edits where, report file, what is left
  (Interrupted agents are not resumed. Start fresh with the report file.)

## Loop and pipeline state
- <loop>: green | red | NOT-RUN (<reason>), as of <time>

## Open findings
- <id> <severity> <one line> (source <path>)

## Decisions made (and why)
- <decision>: <reason>

## Next gate
- <gate id>: user | bench | none, what it checks, who acts

## Waiting on the user (asked once, grouped)
- <question>: what it blocks

## Next 3 actions
1. ...
2. ...
3. ...

## Read first (in order)
1. Master plan sections <§x, §y>
2. Latest cycle outcome or report <path>
3. Bench README, only if the next work touches hardware

## Do not
- <anything that caused trouble last cycle>
```

### 6.3 Start of every orchestrator session (`/start-cycle`)
1. Read `CLAUDE.md` (automatic), then `_1.Plans/HANDOFF.md`. Nothing else yet.
2. Check reality against the handoff: `git status -s` and `git log --oneline -5` in the repo and each
   worktree; list cycle report files modified since the handoff time. Note any difference.
3. If "Loop and pipeline state" is not green or is older than the last commit, have the build-runner
   run the logic and firmware pipeline once and read only its handback.
4. Read only the files under "Read first".
5. Post a plan of at most 5 lines (cycle goal, next 3 actions, agents to start), with blocking
   questions grouped under it. Wait for the user's go if the next step needs a decision or a gate.

### 6.4 End of every cycle (`/handoff`)
Triggered by the end of a cycle, about 150k context, or about 85% of the window.
1. Start no new agents. Let running ones finish, or stop them.
2. **Commit the cycle's work** on the working branch, in one Bash call. Commit work whose checks
   passed or are reported NOT-RUN with a reason. Unreviewed or partial edits are not committed;
   they stay where they are and are listed under "In progress or interrupted".
3. If the project uses a code-graph tool, run it once from the orchestrator's own session, never a
   subagent. Report NOT-RUN if it is missing.
4. Write `HANDOFF.md` from the template, copy it to `handoff-log/`, and update the plan's status
   section and the cycle report index. Record the HEAD from step 2. Under "pushed", write
   "yes, with this handoff commit" if the user asked for a push, otherwise "no".
5. **Commit the handoff and docs, and push if the user asked, in one Bash call:**
   `git add <docs> && git commit -m "docs: handoff cycle NN" && git push` (drop `&& git push` if
   no push was asked). One push covers the work and the handoff. Never merge to `main`.
6. If the push fails, tell the user, and fix the "pushed" line in `HANDOFF.md` with an amended
   commit. The next `/start-cycle` checks the real state anyway (Part 6.3 step 2).
7. Tell the user: the commits made, whether the branch was pushed, and "Handoff written at
   _1.Plans/HANDOFF.md. Start a new session and run /start-cycle." Then stop.

---

## Part 7. Bench rules (home: the bench section of `AGENTS.md` or the bench README; `CLAUDE.md` points there)

- Opening the serial port resets the board. Use one persistent serial session and stop it before
  flashing. Send whole lines only.
- The oscilloscope SDK needs exclusive access: the user closes the scope GUI first.
- Measurement verdicts come from the analysis tools, never from a screenshot.
- Before bench work, record the user's saved device settings; restore them afterwards.
- Before a timing capture, confirm the generator state over serial (running, sweep off).
- Raw captures and firmware images stay local; commit only reports and logs. Never force-add
  ignored files.
- Redact secrets (for example the SoftAP password) from serial logs before committing.

---

## Part 8. Cycle practice (home: the cycle orchestration skill)

- Run diff-stage refuters every cycle on code with no native test seam (serial CLI, main wiring).
- Use mutation checks on new logic; a surviving mutant usually means a missing boundary test.
- Budget flash and RAM with real headroom when planning a cycle.

---

## Part 9. Session A: consolidation (Opus 5.5 high; Fable 5.2 only with plenty of window left)

Goal: every instruction file in the repo agrees with Parts 2 to 8, each rule has one home, and the
new agents, hook and commands exist. No build, pipeline or flash. No cycle work. No resuming the
old session or messaging its agents.

### Division of work
- The session reads the instruction files itself: `CLAUDE.md`, `AGENTS.md`, every
  `.claude/agents/*.md`, every `.claude/skills/*/SKILL.md` and the files they reference,
  `.claude/commands/` and `.claude/settings*.json`. These are what is audited, so their reading is
  never delegated.
- The scout lists files, runs greps, and pulls the status, decisions and process sections of the
  plan documents in `_1.Plans/`. It quotes verbatim with file:line, never paraphrases, states when a
  search found nothing, writes to a file and returns only the path.
- Edits: the session writes an edit spec file with the exact old and new text for each change. A
  Sonnet worker applies it with exact-match edits and reports any change that did not apply. The
  session then reviews `git diff`. If no worker has an Edit tool, the session edits itself.
- Agents are dispatched by name with no model override.

### Phase 1: audit (read only)
1. Read Parts 2 to 8 of this file and the instruction files above.
2. Confirm with `claude-code-guide`: the agent frontmatter keys for model, turn limit and effort,
   and the PreToolUse hook format.
3. Write `_1.Plans/handoff-log/2026-12-18-consolidation-audit.md`: a table of every instruction that
   conflicts with this guide, duplicates another file, or is missing. Columns: file:line, what it
   says, what this guide says, proposed fix (edit, delete, move to its home, keep). For rules stated
   in several places, propose the single home and pointers. Known conflict to look for: advice to
   resume a stopped agent by message.
4. Change only process rules. Technical rules (ISR rules, pin tables, capture methods) stay as they
   are unless they contradict a Part 2 rule; flag those instead of editing.
5. Stop. Give the user a summary of at most 15 lines and the answers from step 2. Wait for the go.

### Phase 2: apply (after the user's go)
1. Apply the approved audit fixes.
2. Agent definitions per Part 5: architect to Opus 5.5 with high effort if supported; create
   `adviser.md`; refuters to Sonnet 5.5; confirm worker and Haiku assignments. Each worker
   definition gets a pointer to Part 3's home plus the handback format.
3. Add the anti-polling hook (Part 3.1). Test it: `sleep 1; echo hi` must be blocked and a normal
   command must run. Hooks reload live through the file watcher, with no `/hooks` approval needed
   (verified in Session A). Never skip the test.
4. Write the `CLAUDE.md` sections "Standing rules", "Agent rules" and "Orchestrator protocol" from
   Parts 2 to 4, and pointers for Parts 5 to 8.
5. Create `.claude/commands/start-cycle.md` and `.claude/commands/handoff.md` from Part 6.
6. Commit automatically as `chore: consolidate agent workflow`. Push only if the user asked.
7. Report: every changed file, what was tested, anything that couldn't be set, and the commit.

---

## Part 10. Session B: inventory and first handoff (Opus 5.5 medium)

Starts only after Session A is committed. Read-only until the inventory is written to
`_1.Plans/handoff-log/2026-12-18-inventory.md`. No build, pipeline or flash. No resuming the old
session or messaging its agents.

1. **Save what could vanish.** The old session's outputs were copied to
   `~/sg-agent-outputs-2026-12-17/`. Find the `tasks/` folder of session
   `f2a995e5-6d44-40a5-99b3-85c1ee13d0a4` inside it; only if missing, check
   `/tmp/claude-1000/-home-mfares-0-Projects-00-Signal-Generator/f2a995e5-6d44-40a5-99b3-85c1ee13d0a4/tasks/`.
   Copy what you find to `_1.Plans/handoff-log/old-session-task-outputs/`.
2. **Code state:** `git status -s`, `git log --oneline -10`, `git stash list` and unpushed commits in
   the main repo (branch `claude/loving-bell-nf5984`) and every worktree (`git worktree list`; at
   least `/home/mfares/0.Projects/00.Signal_Generator-c21P4`). List uncommitted changes per worktree.
3. **Isolated build copies:** for each folder under `~/.cache/sg-c20/` and `~/.cache/sg-c21/`, record
   what it is, its diff against its source branch and its last log result.
4. **Progress and report files:** list `_1.Plans/.cycle20-reports/` and `.cycle21-reports/` with
   modification times; read the status lines of `GR2fix-progress.md`, `B-progress.md` and every
   `diff-refute-*.md`. Read only the status sections of `_1.Plans/21.P4-IDF-Port_plan.md` in the
   `/home/mfares/0.Projects/00.Signal_Generator-c21P4` worktree (it is not in this worktree).
5. **Agents cut off at 23:29 Cairo on Dec 17** (verify each): cycle 21 architect (plan revision,
   Fable); core fix "AppProfile lent key lifetime" (firmware-core, work in `~/.cache/sg-c20/keyfix`,
   unreviewed); gate V `run_pipeline --all` (build-runner); gate V refuters isr-timing and
   ownership-races (check their report files); G-R2 platform fix round (check
   `GR2fix-progress.md`). Record what each finished, where its edits are and whether its report exists.
6. **Rulings waiting on the architect** (verify against the plan): parity F4 to F6, the 2xB heap
   check, the store size rule, WS TOO_LARGE. For each, where it is discussed and the options.
7. **Mine the old transcript** (`ls ~/.claude/projects/*/f2a995e5*`) with `grep` and `jq`, or `python3 -I` streaming JSON lines, for
   decisions, rulings and handback reports ("ruling", "accepted", "decided", "deviation"). Never load
   it whole. Record anything not already in a plan or report file, with its time.
8. Stop. Summarize the inventory for the user and wait for the go.
9. Write `_1.Plans/HANDOFF.md` from the Part 6.2 template, marking anything unconfirmed as
   "unverified". Earlier state for reference: T1 native board test at `f29d042` (68/68 logic tests);
   K1 board.h comments and B1 fix round finished; gate V board-independence refuter finished
   (0 critical or major, 8 minor, `diff-refute-V-board.md`).
10. Commit automatically (`docs: first handoff cycle 21`). Push the branch only if the user asked
    in this session. Never merge to `main`.
