# Scout: git state of all worktrees (read-only)
Date: 2026-12-19. Repo: /home/mfares/0.Projects/00.Signal_Generator. No build, no writes to repo.
Graphify: not used (task is git state, not code questions).

## Worktrees
Command: `git worktree list`
```
/home/mfares/0.Projects/00.Signal_Generator        99a0919 [claude/loving-bell-nf5984]
/home/mfares/.cache/sg-c21/V                       9b4c028 (detached HEAD)
/home/mfares/0.Projects/00.Signal_Generator-c20L   2afcf3a [claude/c20-L]
/home/mfares/0.Projects/00.Signal_Generator-c20Wui d895a49 [claude/c20-Wui]
/home/mfares/0.Projects/00.Signal_Generator-c21P4  9b4c028 [claude/c21-P4]
```

## Per worktree

### 1. Main repo (claude/loving-bell-nf5984), HEAD 99a0919
- Upstream: origin/claude/loving-bell-nf5984, "ahead 4" (git branch -vv). Unpushed (`@{u}..`): 4 commits: 99a0919, f61ef67, 8297953, 1145053.
- HEAD in claude/loving-bell-nf5984: YES (it is the branch tip).
- `git rev-list --count main..HEAD` = 118. Merge-base with main: a170eab.
- `git status -s`: 10 tracked modified, untracked: .pipeline-g9pf/, .pipeline-g9ui-pre/, .pipeline-g9ui/, .pipeline-r1/, .pipeline-r2/, .pipeline-r3b/, .pipeline-u0/, .pipeline-w1/, _1.Plans/handoff-log/old-session-task-outputs/, captures/cycle20/, test/test_rec_store_wedge.cpp (not descended).
- `git diff --stat`: 10 files, 273 insertions(+), 73 deletions(-). `git diff --cached --stat`: empty.
- Modified tracked files (one line each, from `git diff -U0`):
  - .claude/settings.local.json: permission allowlist additions (git add/commit/stash/push to loving-bell, pio, pipeline, cmake/npm/emcc, graphify, python3) plus a trailing newline change at EOF.
  - _1.Plans/.cycle20-reports/orchestrator-notes.txt: +19 lines of cycle 20 orchestrator notes (G-M1 PASS, FW1 figures, bench results 2026-12-17, W-kbd fix, C21 commit log).
  - core/app_profile/AppProfile.cpp:113-115: player gets a copy of the key in `lent_key[idle]` instead of `st->work.key` (fix so the lent key outlives the next put).
  - core/app_profile/AppProfile.h:57: adds `char lent_key[2][64]` member.
  - core/rec_store/PackStore.cpp: large change (+~240/-~80): scanning open with `slotKey`, `swapSlots`, heap sort of index in open(), `kFailed` mode 3 handling.
  - core/rec_store/PackStore.h: adds `noSpace` callback, mode 3 "failed", `scanning` flag.
  - graphify-out/cache/last_query_stamp: timestamp value only (cache stamp).
  - test/native_tests.manifest: adds test_rec_store_wedge target line.
  - test/rec_ram_file.h: fake file ops gain commit_then_fail / die_after_commit / report_space / last_no_space switches; memset cast.
  - test/test_app_profile.cpp: adds testLentKeyOutlivesWork (+23 lines) and its call.

### 2. /home/mfares/.cache/sg-c21/V, HEAD 9b4c028 (detached)
- Branch: none (`HEAD does not point to a branch`). Upstream: unknown/not applicable.
- Log (10): 9b4c028 Cycle 21 gate V fixes; f29d042 T1; 90e02cc B4+B5; 184e3da D1; e513b62 K1; 9d1ee4a B3; 2d367de B1+B2; 00c097a plan rulings; bb3178b A1; (f84e66d CP1 is 10th line in the 10-commit log).
- `git status -s`: clean (no output). diff stats: empty.
- main..HEAD count: 122. Merge-base with main: a170eab.
- Unpushed: unknown (no branch, so no upstream; not a branch ref).
- HEAD contained in loving-bell: NO.

### 3. /home/mfares/0.Projects/00.Signal_Generator-c20L, branch claude/c20-L, HEAD 2afcf3a
- Upstream: none configured. Unpushed: no upstream; main..HEAD = 101. Merge-base with main: a170eab.
- `git status -s`: `?? _1.Plans/.cycle20-reports/L6-progress.md` (untracked file). diff stats: empty.
- Log top: 2afcf3a L6 loop B PASS; 6c36730 L5; eae466d L4; 3300e5e L3; 0212a90 L2; 6cfcf9b G1; ...
- HEAD contained in loving-bell: YES.

### 4. /home/mfares/0.Projects/00.Signal_Generator-c20Wui, branch claude/c20-Wui, HEAD d895a49
- Upstream: none configured. Unpushed: no upstream; main..HEAD = 97. Merge-base with main: a170eab.
- `git status -s`: clean. diff stats: empty.
- Log top: d895a49 W2 WIFI page; feff1a3 W1 station-first WiFi driver; 6cfcf9b G1; 3d8ad82; 1ea5f7c.
- HEAD contained in loving-bell: YES.

### 5. /home/mfares/0.Projects/00.Signal_Generator-c21P4, branch claude/c21-P4, HEAD 9b4c028
- Upstream: none configured. Unpushed: no upstream; main..HEAD = 122. Merge-base with main: a170eab.
- `git status -s`: clean. diff stats: empty.
- Same HEAD as worktree V (9b4c028); log identical to section 2.
- HEAD contained in loving-bell: NO.

## Repo-wide
- `git stash list`: empty (0 stashes). No date/branch to report.
- `git branch -vv`:
```
  claude/c18-editor-wasm    068b33f Cycle 18 G6: diff-review fixes ...
  claude/c19-r3a            9ccdae0 Cycle 19 R3a (2/2): WaveRaster model ...
+ claude/c20-L              2afcf3a (/home/mfares/0.Projects/00.Signal_Generator-c20L) Cycle 20 L6 ...
+ claude/c20-Wui            d895a49 (/home/mfares/0.Projects/00.Signal_Generator-c20Wui) Cycle 20 W2 ...
+ claude/c21-P4             9b4c028 (/home/mfares/0.Projects/00.Signal_Generator-c21P4) Cycle 21 gate V fixes ...
* claude/loving-bell-nf5984 99a0919 [origin/claude/loving-bell-nf5984: ahead 4] chore: session A follow-ups
  main                      a170eab [origin/main] CKP-Generator-with-Android-App-Baseline-Dec.11.2026
```
  Note: claude/c20-L, claude/c20-Wui and claude/c21-P4 have no upstream (no push). V worktree has no branch.
- `git remote -v` names: origin (fetch and push).

## Gaps (unknown)
- Unpushed count for V worktree: unknown (detached, no branch).
- Whether c20-L, c20-Wui, c21-P4 branches exist on origin: not checked (no fetch run; read-only, no network).
- Diff-hunk descriptions are from `git diff -U0` first 40 lines per file; PackStore.cpp (~320 changed lines) described only from its first hunks.

## Checks
- Spot-checked with sed/grep: AppProfile.cpp:113-115 (lent key), AppProfile.h:57, rec_ram_file.h:25-26, .claude/settings.local.json:40 and :48 all reproduced.
