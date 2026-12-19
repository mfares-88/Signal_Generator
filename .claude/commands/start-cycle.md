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
