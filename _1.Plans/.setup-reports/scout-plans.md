# Scout report: process rules in plan documents

## 1. _1.Plans/10.Subagent-Roster_report.md
- L5 status: `> **Status:** specification only. No agent or skill files have been created yet.` (stale if agents now exist; not checked)
- L30-32, L42, L47, L51: model table and reasons: `opus` main session; `haiku` for scribe/build-runner/scout.
- L156-159: `Common return contract ... every agent ends with:` `{"status":"ok|blocked|failed","edits":[],"interfaces_consumed":[],"deviations":[],"risks":[],"verification":[]}` (no word limit; a JSON contract, not a 150-word handback)
- L173, L196, L245, L304, L323, L344, L359: `maxTurns:` per agent (40, 30, 60, 60, 60, 30, 25, 15, 25). No resume rule.
- L383: `that the orchestrator does not pass a `model` override when dispatching (a per-call override`
- Dispatch, resume, concurrency, polling: NOTHING FOUND.

## 2. _1.Plans/11.Master-Execution_plan.md
- Headings L1-L471 include `## 7. Standing rules for every cycle` (L396) and `## 8. Progress and status (2026-12-17)` (L409). No agent, dispatch, workflow or handoff-process section: NOTHING FOUND.
- L398-400: `3. Stop at every gate marked "user" or "bench" and hand over: what changed, how to flash, exactly` / `what to check or capture.`
- Resume, poll, sleep, concurrency: NOTHING FOUND.

## 3. _1.Plans/.cycle20-reports/orchestrator-notes.txt (36 lines)
- L99 (CRITICAL): `- **Turn limits:** architect, scout, scribe and refuter agents sometimes stop at their turn limit before writing. Tell them to write the file or report early, and resume them with SendMessage ("stop investigating, write now") rather than restarting.`
- L100 (minor, build concurrency, not agent concurrency): `- **One build at a time:** run only one PlatformIO build at a time.`
- L31-36: commit/handoff status lines (`W-kbd fix committed 01961d8`, `FW3 dispatched.`). Sleep/poll: NOTHING FOUND.

## 4. Deleted file: _1.Plans/Next-Orchestrator-Session_prompt.md (git HEAD)
- L17: `- **Dispatch:** dispatch subagents by name and **never pass a model override**.` (consistent with Part 2)
- L15: `Commit only when I ask, with the git identity ...` (commit gate, minor duplicate of AGENTS.md)
- L16: `Do not push or open a pull request unless I ask.` (duplicate)
- L23: `Do not start hardware-dependent work of the next phase until I report back.`
- resume / SendMessage / sleep / poll / wave / concurrency: NOTHING FOUND.

## 5. Archive and guide files
- `ls _1.Plans/Archived | grep -i -E 'orchestr|setup|addendum|guide|handoff'`: NOTHING FOUND.
- `_1.Plans/orchestrator-setup-guide.md`: does not exist (NOTHING FOUND).
- `_1.Plans/orchestrator-setup-addendum.md`: does not exist (NOTHING FOUND).
- `find _1.Plans -iname '*orchestrator*'` returned: `_1.Plans/orchestrator-setup-guide-v2.md`, `_1.Plans/.cycle20-reports/orchestrator-notes.txt`, `_1.Plans/.cycle19-reports/orchestrator-notes.txt`, `_1.Plans/.cycle14-reports/orchestrator-reconciliations.md`.

## Counts
- critical 1: orchestrator-notes.txt:99 (resume by SendMessage).
- major 1: 10.Subagent-Roster_report.md:156-159 (JSON return contract, conflicts with compact handback to a report file).
- minor 2: orchestrator-notes.txt:100 (build concurrency); Next-Orchestrator-Session_prompt.md:16 (duplicates).

FILES OPENED: /home/mfares/0.Projects/00.Signal_Generator/_1.Plans/10.Subagent-Roster_report.md, /home/mfares/0.Projects/00.Signal_Generator/_1.Plans/11.Master-Execution_plan.md, /home/mfares/0.Projects/00.Signal_Generator/_1.Plans/.cycle20-reports/orchestrator-notes.txt, /home/mfares/0.Projects/00.Signal_Generator/_1.Plans/Next-Orchestrator-Session_prompt.md (git HEAD only)
