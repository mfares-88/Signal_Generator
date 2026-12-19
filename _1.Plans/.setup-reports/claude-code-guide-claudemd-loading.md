# Claude Code: what loads into subagents, AGENTS.md, and the skills field

Sources (official, code.claude.com):
- Subagents: https://code.claude.com/docs/en/sub-agents
- Memory, CLAUDE.md and AGENTS.md: https://code.claude.com/docs/en/memory

## Q1. Does a subagent in .claude/agents/<name>.md receive CLAUDE.md (and @imports), or only its body plus the task prompt? What about skills and memory?

Answer: a non-fork subagent receives CLAUDE.md, but not the main conversation.

Documented initial context (sub-agents, "What loads at startup"):
- System prompt: the agent's own prompt (the markdown body of the agent file) plus environment details Claude Code appends. The docs say subagents receive "this system prompt plus basic environment details like the working directory, not the Claude Code system prompt."
- Task message: the delegation prompt written by the parent.
- CLAUDE.md files: "every level of the CLAUDE.md hierarchy the main conversation loads, including ~/.claude/CLAUDE.md, project rules, CLAUDE.local.md, managed policy files, and any AGENTS.md files loaded as project instructions." The built-in Explore, Plan and web-fetch agents skip this. A subagent whose definition sets `omitClaudeMd` loads only managed policy files, or none.
- Git status snapshot.
- Preloaded skills: full content of any skill named in the agent's `skills` field.
- Sibling roster: a system reminder listing `main` and the other named agents.

@imports: the memory page says imports are "expanded and loaded into context alongside the CLAUDE.md that references them" (https://code.claude.com/docs/en/memory, section "Import additional files"). Because the import is part of the loaded CLAUDE.md, it is in the subagent's CLAUDE.md context. The sub-agents page does not restate this for imports specifically; this is an inference from the two pages.

Not inherited: the parent conversation, skills already invoked in the parent, and files the parent already read. Only a fork "inherits the parent conversation instead of starting fresh" (sub-agents page).

Main session skills: not preloaded. Unlisted project, user and plugin skills remain discoverable and invocable by the subagent through the Skill tool. Whether the parent's skill set is otherwise inherited: not documented beyond this.

Main session auto memory: not documented as inherited. The docs state that a subagent with the `memory` field enabled gets instructions for its own memory directory and the first 200 lines or 25KB of its own MEMORY.md. Subagents "can also maintain their own auto memory" (memory page; sub-agents "Enable persistent memory").

## Q2. Does Claude Code read AGENTS.md? If both CLAUDE.md and AGENTS.md exist, which load? Is @AGENTS.md inside CLAUDE.md the documented include?

Answer: yes, from v2.1.277 (https://code.claude.com/docs/en/memory, section "AGENTS.md"). Older versions, and some sessions (Bedrock, telemetry disabled), read CLAUDE.md only before v2.1.281.

Default behaviour (memory page, table and "When Claude Code reads AGENTS.md"):
- AGENTS.md only, no CLAUDE.md or CLAUDE.local.md in the working directory or above: Claude reads AGENTS.md.
- AGENTS.md and a CLAUDE.md or CLAUDE.local.md in the working directory or above: Claude reads the CLAUDE.md files only.
- `~/.claude/CLAUDE.md`, managed CLAUDE.md and `.claude/rules/` do not count for that check and load alongside AGENTS.md.

Setting "Project instructions" (`claude-md-and-agents-md`, configured via `/config` or `pluginConfigs."cc-plugin-agents-md@builtin".options.instructionFiles`) loads both files. Earlier plugin ID `agents-md@builtin` applies before v2.1.285.

Include form: the docs say "A CLAUDE.md that already imports AGENTS.md" is loaded with AGENTS.md included through the import, and show `@AGENTS.md` as a line in CLAUDE.md with Claude-specific instructions below it (memory page, section "Share one file with other coding tools"). Yes, `@AGENTS.md` is the documented way. The docs also offer `ln -s AGENTS.md CLAUDE.md` as an alternative, with a caveat that Edit and Write refuse to write through a symlink.

## Q3. Does the `skills:` frontmatter key on a subagent preload full skill content at start?

Answer: yes. Sub-agents page, frontmatter reference: "Skills to preload into the subagent's context at startup. The full skill content is injected, not only the description." "Preload skills into subagents": "The full content of each listed skill is injected into the subagent's context at startup, up to the first 32 distinct names in the list."

Further documented points:
- The field controls preloading, not access. Without it, the subagent can still discover and invoke project, user and plugin skills through the Skill tool. To block this, omit `Skill` from `tools` or add it to `disallowedTools`.
- Skills with `disable-model-invocation: true` cannot be preloaded.
- A missing or disabled listed skill is skipped, with a warning in the debug log.
- Built-in agents do not preload skills.

## Summary of status

- Q1: confirmed for CLAUDE.md, the agent body and task prompt. Main-session memory inheritance: not documented.
- Q2: confirmed, with the default precedence table and the `@AGENTS.md` import.
- Q3: confirmed, with the 32-name cap.
