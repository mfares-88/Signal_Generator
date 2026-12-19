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
