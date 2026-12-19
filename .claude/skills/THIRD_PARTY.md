# Third-party skills vendored into this repository

Copied unmodified except where noted. Reviewed before copying: every bundled script read in full;
all files scanned for network, credential and destructive commands (none found).

| Skill folder | Source | Commit | Licence | Vendored | Local changes |
|---|---|---|---|---|---|
| `webapp-testing/` | https://github.com/anthropics/skills (`skills/webapp-testing`) | `c82f95bc9d46711013adb11f692bcd915f559ce0` | Apache-2.0 (`LICENSE.txt` in folder) | 2026-12-14 | none |
| `test-driven-development/` | https://github.com/obra/superpowers (`skills/test-driven-development`) | `522986dabe61efd8bee711a6ffe30df679cf6195` | MIT (`LICENSE` in folder) | 2026-12-14 | none |
| `systematic-debugging/` | https://github.com/obra/superpowers (`skills/systematic-debugging`) | same | MIT | 2026-12-14 | two cross-references changed from `superpowers:<name>` to the local skill names |
| `verification-before-completion/` | https://github.com/obra/superpowers (`skills/verification-before-completion`) | same | MIT | 2026-12-14 | none |

## Considered and not vendored

- `pedrominatel/awesome-esp-ai` (`esp-idf` skill, commit `ed3956d8572f7d179a96887d66fbf089d1502720`):
  the repository carries no licence file, so it was not copied. The project skill `esp-idf-rules`
  and the Espressif documentation MCP server (`.mcp.json`) cover the need.

To update a skill: re-clone at a new commit, repeat the review, replace the folder, update this table.
