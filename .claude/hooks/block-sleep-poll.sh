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
