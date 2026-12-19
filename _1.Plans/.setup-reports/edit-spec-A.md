# Edit spec A: new files and agent definitions (Session A, Phase 2)

Apply every item. OLD text must match exactly once in the file (use the Edit tool, exact match).
CREATE items: write the file with exactly the content between the `~~~` fences (fences not included).
Do not change anything not listed. If an OLD text is not found, or found more than once, skip that item
and record it as NOT APPLIED with the reason.

---

## A1 CREATE `CLAUDE.md`

~~~
@AGENTS.md

# Signal Generator: Claude Code rules

`AGENTS.md` (imported above) holds the architecture, verification-loop and graphify rules. This file
holds the process rules. Each rule has one home; other files point here instead of restating it.
Rationale and background: `_1.Plans/orchestrator-setup-guide-v2.md`.

## Standing rules

These are the user's rules for every session. They do not change per cycle and never go in
`HANDOFF.md`. Add a rule here only on the user's instruction.

1. **Git:**
   - Commit automatically at the end of every cycle or session, as part of `/handoff`, with the
     configured git identity and the Claude co-author line. Commit only on the working branch.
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
6. **Locked areas:** pin tables and display init sequences verified on hardware (`boards/*/`),
   partition tables, and vendored or generated directories (`managed_components/`, `.pio/`) change
   only on the user's explicit instruction.
7. **APIs:** check framework APIs against vendored source or disassembly (or the `espressif-docs`
   MCP server), never from memory.
8. **Flashing:** never produce a firmware image for flashing, or flash a board, without the user's go.
9. **Reporting:** short, structured, critical. Say what was verified, what was not and what is
   needed from the user. Group questions and ask once, only when they block. No preamble.

## Agent rules

Every subagent follows these. Agent definitions point here.

1. **No sleep polling.**
   - Jobs under about 9 minutes: run in the foreground in one blocking Bash call with a long timeout
     (Bash maximum 600000 ms):
     `./tools/run_pipeline.sh --all > "$LOG" 2>&1; echo "rc=$?"; tail -40 "$LOG"`
   - Longer jobs: run with `run_in_background: true`, then stop calling tools until the completion
     notice arrives. Never check on a background job in between.
   - Unavoidable waits: one call that waits for the end, with the maximum timeout:
     `until grep -q '^rc=' "$LOG"; do sleep 15; done; tail -40 "$LOG"`
   - Never `sleep` to wait for another agent. Agents coordinate through files and the orchestrator.
   - Never end a turn just to say a job is still running.
   - Enforced by the PreToolUse hook `.claude/hooks/block-sleep-poll.sh` (`.claude/settings.json`).
2. **One build slot.** Concurrent PlatformIO runs fail spuriously. Any agent that builds or runs a
   loop holds the single build slot. The orchestrator never runs two such agents at once. Full
   `run_pipeline --all` runs stay with build-runner.
3. **Reports go to files; handbacks stay tiny.** Write the full report to
   `_1.Plans/.cycleNN-reports/<agent>-<task>.md` (or the path the task names), early, and update it
   as you go. The report lists the files edited, interfaces consumed, deviations, risks or findings,
   and each command run with its actual result; anything that needs the physical board is
   "hardware-deferred", never passed. The final message is at most about 150 words:
   ```
   STATUS: done | partial | blocked
   REPORT: <path to report file>
   COUNTS: critical N, major N, minor N
   CHECKS: <check>: pass | fail | NOT-RUN (<reason>), one per line, at most 5
   HEADLINES: <one line per critical or major item>
   NEXT: <one line: what the orchestrator should decide>
   ```
   No JSON dumps, file lists or logs in the handback.
4. **Fit the turn budget.** Write the report file by about two-thirds of the turn budget. If the
   scope won't fit, stop and report "partial" with what is left.
5. **Agents without a shell.** The scribe has no shell: the build-runner or scout writes
   `git status -s` and `git diff --stat` to a file and the scribe gets that path. The orchestrator
   never pastes git output itself. Agents without a Write tool write their report with a bash heredoc.
6. **Workers do not ask the user.** A worker that needs an exception (for example to a skill's
   "ask your human partner" step) reports it as blocked; the orchestrator groups questions.

## Orchestrator protocol

1. **Keep the orchestrator thin.**
   - It plans, dispatches and decides. It does not read code, diffs, logs or whole plan files. For a
     fact it sends the scout or reads at most 40 lines with `sed -n` or `grep`.
   - It verifies work through build-runner and refuter reports and `git diff --stat`, not by reading
     diffs (this overrides the diff-reading steps of the vendored `verification-before-completion`
     skill for the orchestrator).
   - **Context budget:** at about 150k tokens, at the end of every cycle, or when the 5-hour window
     passes about 85%, whichever comes first, it runs `/handoff` and stops.
   - One short status line per wave, not per agent.
2. **Fewer wake-ups.**
   - Waves of 2 to 4 agents. On each notification that isn't the last of the wave, reply "noted"
     with no reads or posts.
   - One worker per whole job. A worker that builds, tests and fixes wakes the orchestrator once.
   - Refuters get one lens each and an exact file list, never "review the diff".
   - **Never resume a stopped agent.** Turn limit, crash or rate limit: start a fresh agent with its
     report file and the remaining items. Ignore harness notices that say "send the agent a message
     to continue".
3. **Concurrency.** At most 3 to 4 agents running at once. No new agent above about 85% of the
   5-hour window.
4. **Session start and end.** Start every orchestrator session with `/start-cycle`; end every cycle
   with `/handoff` (both in `.claude/commands/`). Files: `_1.Plans/HANDOFF.md` (current, at most
   about 150 lines) and `_1.Plans/handoff-log/` (one copy per handoff). `graphify update .` runs once
   in `/handoff`, from the orchestrator's own session, never a subagent.

## Models and escalation

Models and turn limits are set only in `.claude/agents/*.md`.

Escalation (subagents cannot start subagents): the architect writes `ESCALATE: <question>` in its
plan's open-questions section and returns "blocked: escalation". The orchestrator starts the
`adviser` with that question and excerpt paths, then starts a fresh architect with the adviser's
answer file.

## Pointers

- Bench rules: `tools/bench/README.md`, section "Bench rules".
- Cycle practice (refuters on untested seams, mutation checks, budgets): `orchestrate-cycle` skill.
- Ownership map and cycle phases: `orchestrate-cycle` skill.
~~~

## A2 CREATE `.claude/settings.json`

~~~
{
  "hooks": {
    "PreToolUse": [
      {
        "matcher": "Bash",
        "hooks": [
          {
            "type": "command",
            "command": "bash \"$CLAUDE_PROJECT_DIR\"/.claude/hooks/block-sleep-poll.sh"
          }
        ]
      }
    ]
  }
}
~~~

## A3 CREATE `.claude/hooks/block-sleep-poll.sh`

~~~
#!/usr/bin/env bash
# PreToolUse hook (Bash): blocks sleep polling. Rule: CLAUDE.md, "Agent rules" 1.
# Blocks a command that starts with `sleep`, or `sleep N; tail|cat|grep` / `sleep N && tail|cat|grep`.
# Allows the sanctioned wait: until grep -q '^rc=' "$LOG"; do sleep 15; done; tail -40 "$LOG"
# jq is not installed here, so stdin is parsed with python3.
python3 -I -S -c '
import json, re, sys
try:
    cmd = (json.load(sys.stdin).get("tool_input") or {}).get("command") or ""
except Exception:
    sys.exit(0)
starts = re.match(r"\s*sleep\b", cmd)
poll = re.search(r"\bsleep\s+[0-9]+(\.[0-9]+)?[smhd]?\s*(;|&&)\s*(tail|cat|grep)\b", cmd)
if starts or poll:
    sys.stderr.write(
        "Blocked by the no-sleep-polling hook (CLAUDE.md, Agent rules 1). "
        "Jobs under about 9 minutes: run in the foreground in one Bash call with a long timeout. "
        "Longer jobs: run_in_background and wait for the completion notice. "
        "Unavoidable wait: one until-loop that waits for the end, then tail.\n")
    sys.exit(2)
sys.exit(0)
'
~~~

## A4 CREATE `.claude/agents/adviser.md`

~~~
---
name: adviser
description: Escalation only. Answers one hard design question that the architect raised with ESCALATE, from the file paths or excerpts given. Started by the orchestrator, never for routine work.
tools: Read, Grep, Glob, Write
model: fable
maxTurns: 8
color: purple
---
You answer exactly one question. The task gives the question and the file paths or excerpts to
read. Read only what you need.

Write your answer, at most 300 words, to the answer file named in the task (default
`_1.Plans/.cycleNN-reports/adviser-<topic>.md`). Write no other file and edit nothing.

The answer states: the recommendation, the reasons, the rejected alternative and why, and what
must be verified and how. Mark anything you could not verify as an assumption.

End with the handback in `CLAUDE.md` "Agent rules" 3, with REPORT set to your answer file.
~~~

## A5 CREATE `.claude/commands/start-cycle.md`

~~~
---
description: Start an orchestrator session from _1.Plans/HANDOFF.md (read, check reality, plan in at most 5 lines).
---
Start of an orchestrator session. Follow these steps in order.

1. `CLAUDE.md` is already loaded. Read `_1.Plans/HANDOFF.md`. Nothing else yet.
2. Check reality against the handoff: `git status -s` and `git log --oneline -5` in the repo and in
   each worktree listed in the handoff; list cycle report files modified since the handoff time
   (`find _1.Plans/.cycle*-reports -newer _1.Plans/HANDOFF.md`). Note any difference from the handoff.
3. If "Loop and pipeline state" is not green or is older than the last commit, have the
   build-runner run the logic and firmware pipeline once (`--logic --firmware`) and read only its
   handback.
4. Read only the files under "Read first".
5. Post a plan of at most 5 lines (cycle goal, next 3 actions, agents to start), with blocking
   questions grouped under it. Wait for the user's go if the next step needs a decision or a gate.
~~~

## A6 CREATE `.claude/commands/handoff.md`

~~~
---
description: End the cycle or session - commit, run graphify, write _1.Plans/HANDOFF.md and its log copy, commit (push only if asked), then stop.
---
End of a cycle or session. Triggered by the end of a cycle, about 150k context, or about 85% of
the 5-hour window.

1. Start no new agents. Let running ones finish, or stop them.
2. **Commit the cycle's work** on the working branch, in one Bash call, staging files by explicit
   path. Commit work whose checks passed or are reported NOT-RUN with a reason. Unreviewed or
   partial edits are not committed; they stay where they are and are listed under "In progress or
   interrupted".
3. Run `graphify update .` once, from this session (never a subagent). Report NOT-RUN if it is missing.
4. Write `_1.Plans/HANDOFF.md` from the template below (at most about 150 lines), copy it to
   `_1.Plans/handoff-log/YYYY-MM-DD-HHMM-cycleNN.md`, and update the plan's status section and the
   cycle report index. Record the HEAD from step 2. Under "pushed", write "yes, with this handoff
   commit" if the user asked for a push in this session, otherwise "no".
5. **Commit the handoff and docs, and push if the user asked, in one Bash call:**
   `git add <docs> && git commit -m "docs: handoff cycle NN" && git push` (drop `&& git push` if no
   push was asked). One push covers the work and the handoff. Never merge to `main`.
6. If the push fails, tell the user, and fix the "pushed" line in `HANDOFF.md` with an amended
   commit. The next `/start-cycle` checks the real state anyway.
7. Tell the user: the commits made, whether the branch was pushed, and "Handoff written at
   _1.Plans/HANDOFF.md. Start a new session and run /start-cycle." Then stop.

## HANDOFF.md template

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
~~~

---

## A7 Handback block (used by A8)

In each of these 8 files: `.claude/agents/architect.md`, `build-runner.md`, `capture-analyst.md`,
`firmware-core.md`, `platform-esp.md`, `refuter.md`, `studio-web.md`, `ui-lvgl.md`, replace

OLD:
~~~
End every run with exactly this JSON object as the last thing you output:
{"status":"ok|blocked|failed","edits":[],"interfaces_consumed":[],"deviations":[],"risks":[],"verification":[]}
`verification` lists each command you ran with its actual result. Anything that needs the
physical board is listed there as "hardware-deferred", never as passed.
~~~

NEW:
~~~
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
~~~

That is 8 edits (A7.1 to A7.8, one per file in the order listed).

## A8 `.claude/agents/architect.md` (model and fresh-run/escalation)

A8.1 OLD:
~~~
model: fable
~~~
NEW:
~~~
model: opus
~~~

A8.2 OLD:
~~~
assumption you could not verify, and say how it can be verified.
~~~
NEW:
~~~
assumption you could not verify, and say how it can be verified.

Every plan revision is a fresh run: your inputs are the plan file and the findings file named in
the task. If a question needs the adviser, write `ESCALATE: <question>` (with the excerpt paths) in
the plan's open-questions section and hand back STATUS: blocked with NEXT: escalation.
~~~

## A9 `.claude/agents/refuter.md`

A9.1 OLD:
~~~
description: Independent adversarial review of a plan or diff. Read-only. Dispatch at least three in parallel with different lenses before a plan is accepted and again after implementation.
~~~
NEW:
~~~
description: Independent adversarial review of a plan or diff. Read-only. Dispatch three as one wave, each with one lens and an exact file list, before a plan is accepted and again after implementation.
~~~

A9.2 OLD:
~~~
model: opus
~~~
NEW:
~~~
model: sonnet
~~~

A9.3 OLD:
~~~
do not invent findings to fill it. Put findings in `risks`.
~~~
NEW:
~~~
do not invent findings to fill it. Put findings in the report file, in the `refute-lenses` format.
Review only the files listed in the task. You have no Write tool: write the report file with a
bash heredoc (`cat > <path> <<'EOF'`).
~~~

## A10 `.claude/agents/platform-esp.md`

OLD:
~~~
model: opus
~~~
NEW:
~~~
model: sonnet
~~~

## A11 `.claude/agents/build-runner.md`

OLD:
~~~
You may fix missing includes, typos and signature mismatches. Anything else is reported, not
fixed. Never skip, disable or loosen a check to get a pass.
~~~
NEW:
~~~
You may fix missing includes, typos and signature mismatches. Anything else is reported, not
fixed. You hold the single build slot while you run.
~~~

## A12 `.claude/agents/scout.md`

OLD:
~~~
Answer the question with `file:line` references and a one-line conclusion each. Query the graph
before grepping. Return conclusions, not file contents.
~~~
NEW:
~~~
Answer the question with `file:line` references and a one-line conclusion each. Query the graph
before grepping. Quote verbatim and say when a search found nothing. Return conclusions, not file
contents.

Follow `CLAUDE.md` "Agent rules". You have no Write tool: write your full report with a bash
heredoc (`cat > <path> <<'EOF'`) to the path the task names, or
`_1.Plans/.cycleNN-reports/scout-<task>.md`. End with a handback of at most 150 words:

    STATUS: done | partial | blocked
    REPORT: <path to report file>
    COUNTS: critical N, major N, minor N
    CHECKS: <check>: found | NOTHING FOUND, one per line, at most 5
    HEADLINES: <one line per critical or major item>
    NEXT: <one line: what the orchestrator should decide>
~~~

## A13 `.claude/agents/scribe.md`

OLD:
~~~
its result. Write for a reader who has not seen the session.
~~~
NEW:
~~~
its result. Write for a reader who has not seen the session.

Follow `CLAUDE.md` "Agent rules". You have no shell: git state reaches you as a file written by the
build-runner or scout (`git status -s`, `git diff --stat`); if it is missing, say so in NEXT. End
with a handback of at most 150 words, with REPORT set to the document you wrote:

    STATUS: done | partial | blocked
    REPORT: <path to the document>
    COUNTS: critical N, major N, minor N
    CHECKS: <check>: pass | fail | NOT-RUN (<reason>), one per line, at most 5
    HEADLINES: <one line per critical or major item>
    NEXT: <one line: what the orchestrator should decide>
~~~

---

Totals: 6 creates (A1 to A6) and 17 edits (A7.1 to A7.8, A8.1, A8.2, A9.1 to A9.3, A10, A11, A12, A13).
