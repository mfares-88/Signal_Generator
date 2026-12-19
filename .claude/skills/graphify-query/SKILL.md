---
name: graphify-query
description: How to use this repository's knowledge graph (graphify-out/) for codebase questions before grepping. Use for "where is", "what calls", "what depends on" questions.
---

# Graphify first, grep second

A graph of the codebase lives in `graphify-out/`. Query it before reading source.

| Need | Command |
|---|---|
| A question about the code | `graphify query "<question>"` |
| How two things relate | `graphify path "<A>" "<B>"` |
| One concept and its neighbours | `graphify explain "<concept>"` |
| Broad orientation | read `graphify-out/GRAPH_REPORT.md` only if the above are not enough |

- Output is truncated to a token budget; if the answer may be cut, re-run with `--budget <n>`.
- Dirty files under `graphify-out/` are expected and are not a reason to skip the graph.
- If `graphify` is not installed: `pip install graphifyy`, then continue. If that is not possible,
  say so and fall back to Grep/Glob.
- The graph can be stale. Confirm any `file:line` you report by opening that line.
- After code changes, the orchestrator runs `graphify update .` (AST only, no API cost).

Report `file:line` references and a one-line conclusion each. Do not paste file contents.
