# Session A assessment (2026-12-19)

Session `1099b94f-c9f3-4a12-ad91-47a7ddaf9ede`, Opus 5.5 (high effort, user setting). Work: guide v2 Part 9
(audit `2026-12-18-consolidation-audit.md`, Phase 2 commit `8297953`). Raw figures:
`_1.Plans/.setup-reports/tokens.md` (token scout) and two recounts by the session (stated below).

## 1. Token use, measured

### Main session

| Source | Calls | input | cache_creation | cache_read | output | peak context, one call |
|---|---|---|---|---|---|---|
| tokens.md (scout, at call 39) | 39 | 84 | 173,625 | 5,567,284 | 61,013 | 272,889 |
| session recount (at call 41) | 41 | - | - | sum of context 6,133,072 | 63,204 | 272,889 (call 18); 196,799 excluding it |

- Calls = distinct `message.id` among assistant entries; duplicate lines of one id carried identical usage (0 differences).
- Call 18 is the advisor consult: its usage includes the server-side advisor call (`server_tool_use`), which
  is why it is about 2x its neighbours (126,722 / 128,836 / **272,889** / 138,512). The main
  conversation's own peak is the latest measured call, 196,799, and it grew a little more during this assessment.
- The assessment phase adds about 10 more main calls after the recount (not measured).

### Subagents (tokens.md)

| Agent (type / task) | Calls | input | cache_creation | cache_read | output | final context | total_tokens reported by Agent result | difference |
|---|---|---|---|---|---|---|---|---|
| scout / repo-wide greps | 4 | 8 | 28,330 | 61,976 | 5,141 | 28,332 | 28,903 | +571 |
| claude-code-guide / frontmatter + hook | 5 | 10 | 54,755 | 164,003 | 6,075 | 54,757 | 55,230 | +473 |
| scout / plan process sections | 5 | 12 | 25,414 | 75,907 | 6,394 | 25,418 | 26,138 | +720 |
| claude-code-guide / CLAUDE.md loading | 5 | 10 | 47,904 | 155,173 | 5,176 | 47,906 | 48,507 | +601 |
| capture-analyst / apply spec A | 6 | 12 | 44,912 | 178,596 | 9,045 | 44,914 | 45,212 | +298 |
| capture-analyst / apply spec B | 4 | 8 | 33,356 | 87,561 | 2,687 | 33,358 | 34,260 | +902 |
| scout / token accounting | 2* | 4 | 12,752 | 8,533 | 1,538 | 12,754 | 18,860 | (*measured itself mid-run) |
| **Subtotal** | 31 | 64 | 247,423 | 731,749 | 36,056 | | | |

Grand total (tokens.md): 70 calls, input 148, cache_creation 421,048, cache_read 6,299,033, output 97,069.

**Cross-check:** each Agent result's `total_tokens` equals that agent's **last call** context plus its last
output (within 0.3k to 0.9k), not its cumulative use. Cumulative cache reads per agent are 2x to 4x the reported
`total_tokens`. Use `total_tokens` as "final context size", never as cost.

## 2. Against Dec 17 (guide Part 1)

| Measure | Dec 17 | Session A |
|---|---|---|
| Orchestrator peak context per call | 190k to 460k; 608k on the architect resume | 196.8k (272.9k billed on the one advisor call) |
| Orchestrator calls | about 400 | 41 measured + about 10 in the assessment |
| Polling calls (`sleep`/`tail`) | 124 | 0 (3 commands contain `sleep`; all are hook tests, see 4) |
| Resumes | 5 architect resumes + 15 "write it now" resumes | 0 |
| Turn-limit hits | 15 (all 10 refuters at 30) | 0 (most calls by one agent: 6, against limits of 15 to 30) |
| Most agents running at once | 8 | 3 |
| Wake-ups | 58 of 60 evening notifications at about 300k each | 9 agent notifications (8 final + 1 interim), each at 127k to 197k |

## 3. Saving from delegated reading (ESTIMATE)

Formula: `gross = (B / 4) × N + (B / 4)` (one cache write, then a cache read on each later call);
`net = gross − C`, where C is what the delegation cost.

| Input | Value | Source |
|---|---|---|
| B, bytes of files the scouts opened | 68,472 (roster 19,983 + master plan 43,744 + cycle-20 orchestrator notes 4,745; greps scout 0, grep output only; deleted prompt read via `git show`, counted 0) | tokens.md |
| B / 4 | 17,118 tokens | |
| N, later main calls that would reread it | 33 (reads at about call 8; calls 9 to 41) | recount |
| gross | 17,118 × 33 + 17,118 = **581,958** tokens | |
| C, scout-plans + scout-greps | cache_read 137,883 + cache_creation 53,744 + output 11,535 + input 20 = 203,182 | tokens.md |
| C, handbacks in main context | about 600 tokens × 33 rereads = 19,800 | estimate |
| **net** | 581,958 − 222,982 = **about 359,000 tokens** | |

Caveats that shrink this figure:
- B is whole-file size. The scout printed line ranges (at most 60 lines each), so a session that read the same
  ranges with `sed -n` would carry perhaps 10 to 15 kB, not 68 kB. The net saving would then be about 0 to 100k.
- The figures mix price classes. Cache reads cost about a tenth of fresh input, cache writes more than fresh
  input, and output several times input. The scouts' cost is mostly cache writes and output, on Haiku. Weighted
  by price, the saving is small, though positive because the scouts ran on Haiku and the main session on Opus.
- The larger, unmeasured benefit: delegating kept 68 kB of plan text out of a context that was already past
  150k at the end of Phase 1.

## 4. Did the rules hold

| Rule | Held | Evidence |
|---|---|---|
| No sleep polling | **Yes** | All 8 transcripts scanned for Bash `sleep N`. Subagents: 0. Main: 3 distinct commands, all deliberate hook tests (the scripted test, blocked by the live hook because its text matched; the live `sleep 1; echo hi`, blocked; the sanctioned `until` loop, which exited at once). The guide agent's 2 hits are doc text inside a heredoc. 0 `run_in_background` calls. |
| Never resume a stopped agent | **Yes** | 0 `SendMessage` calls in all 8 transcripts. Every agent was dispatched fresh. |
| No model override | **Yes** | 0 Agent calls with a `model` parameter (transcript scan). |
| At most 3 agents at once | **Yes** | Waves: 3 (scout, scout, guide), then 1 (guide, started after wave 1 had all reported), then 2 (two workers), then 1 (token scout). |
| Handbacks at most 150 words | **No, 1 of 8** | Worker spec B appended the old JSON contract after its block (about 190 words). Cause: `capture-analyst.md` still held the JSON rule when that worker loaded it, because worker A was editing that file in the same wave. |
| Edits that failed to apply | **None, 0 of 41** | 23 (spec A) + 18 (spec B) applied. Verified by the session: replaying both specs on the HEAD versions reproduces all 15 edited tracked files exactly, and the 6 created files match the spec byte for byte. Deviation: both workers applied edits with a count==1 Python script instead of the Edit tool. |
| "noted" on non-final notifications | Yes | Replies were "noted" only. |
| Thin orchestrator: reads of at most 40 lines outside the instruction files | Yes | Largest non-exempt read: the 40-line grep of the guide agent's report. Instruction files were read whole, as Part 9 requires. |
| Context budget about 150k (Part 4.1) | **No** | The main context passed 150k at about call 22 (just after the audit was written) and reached about 197k. No `/handoff` was run. Session A has its own stop points, so this was a judgment call. By the letter of Part 4.1 it was a breach. |

## 5. Delegation check (3 scout claims, checked by the session)

1. **scout-plans: "`orchestrator-notes.txt:99` tells agents to resume a stopped agent via SendMessage" (critical). WRONG.**
   The file has 36 lines (17 at HEAD~1). A tree-wide grep for the quoted text ("resume them with SendMessage",
   "stop investigating") finds nothing outside `.setup-reports/`. Its "line 100, build concurrency" claim is
   also invented. The brief named this conflict as the expected critical finding, which likely primed the invention.
2. **scout-plans: "`10.Subagent-Roster_report.md:156-159` holds the JSON return contract." RIGHT.**
   `git show HEAD~1:... | sed -n '156,159p'` prints "Common return contract ... every agent ends with:" and the JSON line.
3. **scout-greps: "Hooks: NOTHING FOUND (no "hooks" key, no .claude/hooks dir)." RIGHT.**
   `"hooks"` count: 0 in `settings.local.json` at HEAD~1 and 0 in `~/.claude/settings.json`; 0 files under `.claude/hooks/` in the HEAD~1 tree.

Also checked: the token scout's byte sizes are the current (post-edit) sizes. The pre-edit sizes were 19,931 and 44,001, a difference of 257 bytes at most.

## 6. What to change before Session B

1. **Scout briefs:** do not name an expected finding or its severity. Add to `scout.md`: "Report only line
   numbers you printed; every quote must reproduce with `sed -n`." The orchestrator keeps spot-checking every
   critical scout claim; this session caught a fabricated one only that way.
2. **Context budget:** Session B is read-heavy (old transcripts, report folders, two worktrees). Plan its
   `/handoff` at about 150k: the inventory write-up (step 8) is a natural stop. Count an advisor consult as one
   double-size call. (User-level `autoCompactWindow: 500000` and effort high: the user is handling these.)
3. **Spec-applying worker:** no agent fits. Either add a small Sonnet `editor` agent (Read, Edit, Write, Bash for
   verification; about 15 turns; territory = the spec's file list), or let the guide sanction the count==1
   script method the workers chose. Never run a worker whose own agent file is edited in the same wave.
4. **`jq` is not installed** (agents have no sudo). Guide Part 10 step 7 and token briefs should say
   "`jq`, or `python3 -I` streaming JSON lines", or the user installs `jq`.
5. **Guide text to update:** Part 9 step 3 (hooks reload live through the file watcher; verified in this session,
   with no `/hooks` approval needed); Part 3.2 vs 4.2 (now resolved in `CLAUDE.md` Agent rules 2); Part 5 (add
   `capture-analyst`: Sonnet; `adviser` effort unset).
6. **Session B paths:** `_1.Plans/21.P4-IDF-Port_plan.md` is not in this worktree's `_1.Plans/` (the plans stop at 20).
   Point Part 10 step 4 at the `00.Signal_Generator-c21P4` worktree.
7. **Report `total_tokens` correctly:** handbacks and assessments should call it "final context", and take cost
   from transcript usage sums.
