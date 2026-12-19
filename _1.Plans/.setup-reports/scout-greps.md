# Scout greps: process-rules audit (read-only)
Exclusions applied on every search. Each search capped at 40 lines (`head -40`); search 5 had 42 hits, so it was capped.

## Search 1: other agent-instruction files
- ./AGENTS.md (root agent rules)
- ./tools/capture/README.md
- ./tools/bench/README.md
- ./tools/cloud/README.md
- No CLAUDE.md, GEMINI.md, *.mdc or copilot-instructions.md found.

## Search 2: resume / message advice (cap not reached)
- _1.Plans/orchestrator-setup-guide-v2.md:24 `| Long resumes | The Fable architect was resumed 5 times at 360k to 608k context ...`
- _1.Plans/orchestrator-setup-guide-v2.md:25 `| Turn-limit hits | 15 in the evening ... each followed by a "write it now" resume.`
- _1.Plans/orchestrator-setup-guide-v2.md:129 `- **Never resume a stopped agent.** Turn limit, crash or rate limit: start a fresh agent with its`
- _1.Plans/orchestrator-setup-guide-v2.md:130 `  report file and the remaining items. Ignore harness notices that say "send the agent a message to`
- _1.Plans/orchestrator-setup-guide-v2.md:180 `(Interrupted agents are not resumed. Start fresh with the report file.)`
- _1.Plans/orchestrator-setup-guide-v2.md:291 `resume a stopped agent by message.` (context line not opened; the guide's prohibition at :129 is the same rule)
- Other hits are unrelated prose (plan files, studio/node_modules playwright docs, excluded from scope in practice).

## Search 3: polling / sleep
- NOTHING FOUND for `sleep [0-9]`, `tail -f`, `until .*grep` in the audited scope.
- Hits on `poll` are technical (ISR, healthPoll, polling timers) or skill text: .claude/skills/systematic-debugging/condition-based-waiting.md:60, :77, :86; .claude/skills/webapp-testing/scripts/with_server.py:24. None tell agents to poll with sleep.

## Search 4: model / turn / effort settings outside agent files
- .claude/skills/orchestrate-cycle/SKILL.md:39-48 agent-to-model table (`| \`scout\` | haiku |`, `| \`architect\` | fable |` ...). Describes roster; no override advice.
- _1.Plans/10.Subagent-Roster_report.md:22-24 `Model note: ... use the aliases \`fable\`, \`opus\`, \`sonnet\`, \`haiku\``
- _1.Plans/10.Subagent-Roster_report.md:32-42 roster table with model and effort per agent.
- _1.Plans/10.Subagent-Roster_report.md:169-240 frontmatter `model:`, `effort:`, `maxTurns:` (agent definitions, quoted as hits only).
- No text telling the main session to pass a model override.

## Search 5: report format and git rules (cap reached: 42 hits, first 40 shown)
- .claude/agents/architect.md:23-24, build-runner.md:18-19, capture-analyst.md:17-18, firmware-core.md:19-20, platform-esp.md:24-25, refuter.md:21-22, studio-web.md:19-20, ui-lvgl.md:20-21: `End every run with exactly this JSON object as the last thing you output:` / `{"status":"ok|blocked|failed","edits":[],"interfaces_consumed":[],"deviations":[],"risks":[],"verification":[]}`
- .claude/skills/orchestrate-cycle/SKILL.md:103 `contracts from disk, edit only their assigned files, and return the compact JSON`
- .claude/skills/orchestrate-cycle/SKILL.md:149 `Finish with \`graphify update .\`. Do not commit unless the user asks or the`
- .claude/settings.local.json:40 `"Bash(git commit *)"`; :42 `"Bash(git push origin claude/loving-bell-nf5984*)"` (permission allow-list, not agent instruction text)
- Git rules in AGENTS.md: no commit/push/merge/force wording matched beyond the above.
- Note: the compact JSON handback in agent files (`"status":"ok|blocked|failed"`) is NOT the Part 3.3 format the user asked for (a 150-word text report, file-based). That conflicts with the guide, not with a git rule.

## Search 6: hooks
- `grep -rn '"hooks"' .claude/` : NOTHING FOUND
- `grep -n '"hooks"' ~/.claude/settings.json` : NOTHING FOUND
- `ls .claude/hooks` : No such file or directory

## Severity counts
- critical 0: no text tells agents to resume by message or poll with sleep. The guide forbids both (line 129).
- major 1: the agent-file handback format is the compact JSON object (see search 5), not the Part 3.3 150-word file-based format. Items like this are not in the user's major list by name, so treat as major for conflict with guide Part 3.3.
- minor 1: model-to-agent table duplicated in orchestrate-cycle/SKILL.md:39-48 and 10.Subagent-Roster_report.md:32-42.

FILES OPENED: grep output only (no files opened beyond grep output; the guide line 291 context was not opened)
