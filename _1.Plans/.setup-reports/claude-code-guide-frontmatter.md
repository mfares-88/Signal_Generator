# Claude Code facts: subagent frontmatter, PreToolUse hooks, hook reload, slash commands

Sources (official, fetched 2026-12-19):
- Subagents: https://code.claude.com/docs/en/sub-agents.md
- Hooks guide: https://code.claude.com/docs/en/hooks-guide.md
- Hooks reference: https://code.claude.com/docs/en/hooks.md
- Skills (commands merged into skills): https://code.claude.com/docs/en/skills.md
- Slash commands page: https://code.claude.com/docs/en/slash-commands.md

## Q1. Subagent frontmatter (.claude/agents/*.md)

Source: https://code.claude.com/docs/en/sub-agents.md

Required: `name`, `description`. Field names are case-sensitive camelCase.

(a) `model`: CONFIRMED.
- Aliases: `sonnet`, `opus`, `haiku`, `fable`.
- Full model IDs are accepted, for example `claude-opus-5-5` or `claude-sonnet-5` (the page's examples).
- `inherit` is accepted: it uses the main conversation's model, or the spawning subagent's model for a nested subagent.
- If omitted, the precedence list below applies.

(b) Turn limit: CONFIRMED as `maxTurns`.
- "Maximum number of agentic turns before the subagent stops."
- On the limit, output is returned marked as partial, and Claude can resume the subagent. The partial marking needs Claude Code v2.1.246 or later.
- Range and default: not documented.

(c) Reasoning effort: CONFIRMED as `effort`.
- Allowed values: `low`, `medium`, `high`, `xhigh`, `max`. The levels available depend on the model.
- It overrides the session effort level, but not the `CLAUDE_CODE_EFFORT_LEVEL` environment variable.

Other documented field: `permissionMode` (`default`, `acceptEdits`, `auto`, `dontAsk`, `bypassPermissions`, `plan`, `manual`). It is ignored for plugin subagents.

Example frontmatter from the page:
```
---
name: log-reader
description: Reads long log files and reports the errors it finds
model: haiku
effort: medium
maxTurns: 20
permissionMode: default
---
```

Does a caller's model override frontmatter? CONFIRMED, yes. Precedence, first applicable wins:
1. The per-invocation `model` parameter on the Agent tool call. It accepts an alias only, not a full model ID or `inherit`.
2. The `model` field in the subagent definition (including `inherit`).
3. The `CLAUDE_CODE_SUBAGENT_MODEL` environment variable.
4. The main conversation's model (or the spawning subagent's model for a nested subagent).

Exceptions:
- An installed mod that sets a model in its `agent.spawn` hook replaces the per-invocation parameter.
- `CLAUDE_CODE_SUBAGENT_MODEL_FORCE=1` makes Claude Code ignore the frontmatter `model` field, and Claude cannot pass a model when it starts a subagent.

For `effort`: a per-invocation `effort` parameter overrides the frontmatter field. `CLAUDE_CODE_EFFORT_LEVEL` overrides both.

## Q2. PreToolUse hook format in .claude/settings.json

Source: https://code.claude.com/docs/en/hooks-guide.md and https://code.claude.com/docs/en/hooks.md

Shape (from the docs example, `if` omitted):
```json
{
  "hooks": {
    "PreToolUse": [
      {
        "matcher": "Bash",
        "hooks": [
          {
            "type": "command",
            "command": "${CLAUDE_PROJECT_DIR}/.claude/hooks/block-rm.sh",
            "args": []
          }
        ]
      }
    ]
  }
}
```
Without `if`, the handler runs on every Bash call. The docs example also uses `"command": "\"$CLAUDE_PROJECT_DIR\"/.claude/hooks/..."` form.

Stdin: CONFIRMED. The Bash command is in `tool_input.command`. Example input from the page:
`{ "tool_name": "Bash", "tool_input": { "command": "rm -rf /tmp/build" }, ... }`

Blocking: CONFIRMED.
- Exit code 2 blocks the action. Write the reason to stderr.
- For PreToolUse, Claude receives the stderr as the tool's error, prefixed with the event name, tool name and hook command.
- Exit 0 from PreToolUse does not approve the call; the normal permission flow still applies.

Minimal working example that blocks Bash commands starting with `sleep` (my build from the documented shape; it uses `jq`, which must be installed):

.claude/settings.json:
```json
{
  "hooks": {
    "PreToolUse": [
      {
        "matcher": "Bash",
        "hooks": [
          {
            "type": "command",
            "command": "\"$CLAUDE_PROJECT_DIR\"/.claude/hooks/block-sleep.sh"
          }
        ]
      }
    ]
  }
}
```

.claude/hooks/block-sleep.sh (chmod +x):
```bash
#!/bin/bash
cmd=$(jq -r '.tool_input.command // ""')
if [[ "$cmd" =~ ^[[:space:]]*sleep([[:space:]]|$) ]]; then
  echo "Blocked: sleep is not allowed. Wait for the agent notification instead." >&2
  exit 2
fi
exit 0
```
Note: this matches only commands that start with `sleep`. A command like `cd x && sleep 5` is not matched. The docs say `if` filters are best-effort for compound commands.

## Q3. When hook changes take effect

Source: https://code.claude.com/docs/en/hooks-guide.md (troubleshooting and the settings section)

- CONFIRMED: "If you edit settings files directly while Claude Code is running, the file watcher normally picks up hook changes automatically."
- CONFIRMED: if edits do not appear after a few seconds, the watcher may have missed the change. The docs say to "restart your session to force a reload."
- `/hooks` is documented as a browser for configured hooks. It lists hooks; the page does not describe approving changes there.
- "Session start only": not documented as a rule. The restart advice implies a restart reloads hooks.
- "After approval in /hooks": not documented.
- Related: the `ConfigChange` hook event fires when a settings or skills file changes during a session (https://code.claude.com/docs/en/hooks.md#configchange).

## Q4. Custom slash commands: .claude/commands/ vs skills

Source: https://code.claude.com/docs/en/skills.md and https://code.claude.com/docs/en/slash-commands.md

- CONFIRMED: `.claude/commands/<name>.md` is still supported. The docs say "Custom commands have been merged into skills. Your existing `.claude/commands/` files keep working."
- The docs say to prefer skills for new work (`.claude/skills/<name>/SKILL.md`), because skills support supporting files.
- Both create the same kind of command: `.claude/commands/deploy.md` and `.claude/skills/deploy/SKILL.md` both invoke as `/deploy`.

Frontmatter keys (all optional; only `description` is recommended). Command files accept the same keys except `name` and `paths`.
- `description`: what it does and when to use it. Claude uses it to decide when to apply the skill.
- `argument-hint`: autocomplete hint, for example `[issue-number]`. CONFIRMED.
- `allowed-tools`: tools Claude may use without asking while the skill is invoked. Space- or comma-separated string, or YAML list. CONFIRMED.
- Also documented: `name`, `when_to_use`, `arguments`, `disable-model-invocation` (default false), `user-invocable` (default true), `disallowed-tools`, `model`, `effort`, `context` (`fork`), `agent`, `background`, `hooks`, `paths`, `shell`, `metadata`, `license`, `compatibility`.
- Unrecognized fields are ignored without error (per the skills page).

## Summary of confirmation
- Q1: confirmed for model aliases and full IDs, maxTurns, effort values, and caller-model precedence.
- Q2: confirmed for shape, stdin field, and exit 2 blocking with stderr shown to Claude.
- Q3: partial. File-watcher reload is documented; session-start-only and /hooks approval are not documented.
- Q4: confirmed for commands still supported, and for description, argument-hint and allowed-tools.
