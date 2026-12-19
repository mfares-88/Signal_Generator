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
7. **Agent files and waves.** Never run a worker whose own agent file is edited in the same wave.
8. **Token figures.** Agent `total_tokens` is final context size, not cost; cost comes from
   transcript usage sums.
9. **Reading jobs:** scout (Haiku) for facts you can grep; analyst (Sonnet) for jobs that need
   judgment across files. The orchestrator spot-checks every critical claim from either.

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

Models and turn limits are set only in `.claude/agents/*.md`. The built-in Claude Code advisor stays
off; escalation goes only through the `adviser` agent.

Escalation (subagents cannot start subagents): the architect writes `ESCALATE: <question>` in its
plan's open-questions section and returns "blocked: escalation". The orchestrator starts the
`adviser` with that question and excerpt paths, then starts a fresh architect with the adviser's
answer file.

## Pointers

- Bench rules: `tools/bench/README.md`, section "Bench rules".
- Cycle practice (refuters on untested seams, mutation checks, budgets): `orchestrate-cycle` skill.
- Ownership map and cycle phases: `orchestrate-cycle` skill.
