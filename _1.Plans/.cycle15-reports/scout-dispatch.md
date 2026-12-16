# Cycle 15 scout: serial CLI, WiFi dispatch, ctrl queue

Source: scout agent report, saved by the orchestrator. graphify not installed; read from source.

## 1. Serial CLI (`lib/ui_lvgl/serial_cli.cpp`)

Text words in `dispatch_text()` (96); whitelist at 441-456.

| Command | Lines | Action | Reply |
|---|---|---|---|
| `LIST` | 112-115 | direct `emit_pattern_list()` | names, one per line |
| `SELECT <key>` | 116-135 | lookup in CLI, queue `MSG_SELECT_NAMED` (.rodata key) | `OK` / `ERR unknown key` / `ERR queue full` |
| `COMPILE <dsl>` | 136-144 | heap copy, `MSG_LOAD_DSL`, no length cap | `OK` / `ERR queue full` / `ERR oom` |
| `SAVE [user/]<name>` | 145-167 | `MSG_SAVE_USER`, `dsl_source=nullptr` | `OK` / `ERR queue full` |
| `LOAD [user/]<name>` | 168-182 | **direct** `PatternStorage::loadDsl` (172), then `MSG_LOAD_DSL` | `OK` / `ERR no such pattern` |
| `DELETE [user/]<name>` | 183-188 | **direct** `PatternStorage::deletePattern` (186) | `OK` / `ERR not found` |
| `CAPTURE START\|STOP` | 189-203 | `MSG_CAPTURE_START` val=2 hardcoded (194) / `MSG_CAPTURE_STOP` | `OK` / usage |
| `SWEEP lo hi mode iv` | 204-213 | `MSG_SET_SWEEP`, no range/mode check, queue-full ignored | `OK` after 4 fields |
| `COMP` | 214-217 | — | `ERR COMP removed` |
| `START` / `STOP` | 218-234 | `MSG_START` / `MSG_STOP` | `OK` / `ERR queue full` |
| `STALLTEST` | 224 | `MSG_DEBUG_STALL` | `OK` |
| `STAT` | 225 | `MSG_STATUS` (manager prints) | from manager |
| `ISRCOST` | 226 | `MSG_DEBUG_ISRCOST` | from manager |
| `RPM <v>` | 235-241 | `MSG_SET_RPM` raw %u, manager clamps | always `OK` |

Legacy opcodes `legacy_opcode()` (247; detection 383-483): `a` no-op; `L` list; `n` builtin count; `N` print CLI-local `s_current_legacy_idx` (65); `p` slot count; `P` table CSV; `R` print `g_rpm`; `r` 6 bytes HI-first, 2 s timeout → `MSG_SET_SWEEP` mode 1; `s` **direct** `NvsStore::saveAllFromGlobals()` (313); `S <idx>` sets idx, `MSG_SELECT_NAMED` silently; `X` advance idx + select + print; `c`/`C` stubs (C writes 22 zeros, c swallows 21 bytes).

## 2. WiFi (`cmd_dispatch.cpp`, `wifi_link.cpp`)

`cmd_dispatch()` (201); all enqueues via `sendCtrlMsg()` (counts drops).

| Verb | Lines | Action | Ack errors |
|---|---|---|---|
| `rpm` | 205-210 | `MSG_SET_RPM`, needs `v` | `bad rpm` |
| `start`/`stop` | 212-219 | `MSG_START`/`MSG_STOP` | queue full |
| `invert` | 221-226 | `MSG_SET_INVERT` (missing v = 0) | queue full |
| `selBuiltin` | 228-235 | `MSG_SELECT_BUILTIN`, i<0 rejected | `bad index` |
| `selNamed` | 237-247 | lookup then `MSG_SELECT_NAMED` | `bad key` / `unknown key` |
| `loadDsl` | 249-268 | heap copy, 2048 cap **silent truncation**, `MSG_LOAD_DSL` | `bad src` / `oom` / queue full |
| `sweep` | 270-284 | `MSG_SET_SWEEP`, missing fields = 0, no validation | ok if queued |
| `comp` | 286-289 | — | `unsupported` |
| `capStart` | 291-297 | `MSG_CAPTURE_START` optional `revs` | queue full |
| `capStop` | 298-301 | `MSG_CAPTURE_STOP` | queue full |
| `save` | 303-337 | `MSG_SAVE_USER`, key required, optional src | `bad key` / `oom` / queue full |

Link frames in `wifi_link.cpp` `handleLinkFrame` (347-354), never queued: `hello` (338-345: link, tel, catalog), `list` (`cmd_emit_catalog` cmd_dispatch.cpp:178), `scan` (284, blocking `WiFi.scanNetworks`), `provision` (309; `WifiCreds::save` 321, `beginStaJoin`), `forgetWifi` (329; `WifiCreds::clear`, `ESP.restart()` 333).

`tel` (`buildAndSendTelemetry` 357-387, 125 ms): `rpm, baseRpm, run, pat, deg, mask, inv, edge, cycUs, drop, stall` via `WifiLinkTelemetry` hooks (`gWifiHooks` main.cpp:970-985; getters 936-962): run=`gRunning`, rpm=`sweepCurrentRpm()`, baseRpm=`g_rpm`, pat/deg/mask=`gActivePattern`, inv=`gInverted`, edge/cycUs=`gGen`, drop=`gUiMsgDropCount` (critical section), stall=`s_stall_count`. `wlDslError` exists but is not in `tel`.

## 3. ctrl_msg.h

Payload union 34-56; `gCtrlQ` depth 16 (main.cpp:1058).

| MsgType | Payload | Senders | Consumer (main.cpp) |
|---|---|---|---|
| `MSG_SET_RPM` | val | UI, serial RPM, WiFi rpm | clamp 100-6000, setRpm, gCfg/g_rpm, sweep base, NVS debounced (534-560) |
| `MSG_SET_PATTERN` | val | **none (dead)** | 562-590 |
| `MSG_START` / `MSG_STOP` | — | UI, serial, WiFi | 590-612 |
| `MSG_SET_INVERT` | val | UI, WiFi | 614-626 |
| `MSG_SELECT_BUILTIN` | val | UI, WiFi | 628-653 |
| `MSG_SELECT_NAMED` | name (.rodata) | serial SELECT/S/X, WiFi selNamed | 655-690 |
| `MSG_LOAD_DSL` | name (heap, freed by consumer) | serial COMPILE/LOAD, WiFi loadDsl, UI `cb_send_dsl` | 692-724 |
| `MSG_LOAD_TABLE` | raw | **none (dead)** | 726-744 |
| `MSG_SET_SWEEP` | sweep | serial SWEEP/r, WiFi sweep, UI direct | 746-763 |
| `MSG_CAPTURE_START` | val revs | serial (2), WiFi | `captureStart(PIN_CAPTURE_IN, revs)` 765-773 |
| `MSG_CAPTURE_STOP` | — | serial, WiFi | 775-794 |
| `MSG_SAVE_USER` | save.name, save.dsl_source (heap) | serial SAVE, WiFi save | 796-828 |
| `MSG_STATUS` | — | serial STAT | 830-833 (prints after health poll) |
| `MSG_DEBUG_STALL` | — | serial | 836-842 |
| `MSG_DEBUG_ISRCOST` | — | serial | 844-846 |

`sendCtrlMsg()` (main.cpp:196-207) is the only enqueue that counts drops; serial CLI uses `xQueueSend` directly.

## 4. Serial vs WiFi differences

| Behaviour | Serial | WiFi |
|---|---|---|
| RPM | sscanf, always OK | strtol, `bad rpm` |
| Invert | **no verb** | `invert` |
| Select builtin | no text verb (S/X use NAMED) | `selBuiltin` |
| Select named | lookup duplicated (serial_cli.cpp:120 / cmd_dispatch.cpp:243) | same |
| Load DSL | COMPILE unbounded; LOAD reads storage | 2048 cap, silent truncation |
| Save | no src → placeholder alias | key required, optional src |
| Sweep | needs 4 fields | defaults 0; neither checks mode |
| Capture start | revs=2 fixed | optional revs |
| Delete | direct storage | none |
| Comp | `ERR COMP removed` | `unsupported` |
| List | names | JSON catalog |
| STAT / ISRCOST / STALLTEST | yes | none |
| Drop counting | none | yes |

## 5. Bypasses

Serial: `PatternStorage::loadDsl` (172), `PatternStorage::deletePattern` (186), `NvsStore::saveAllFromGlobals` (313, from loopTask); legacy `R/N/p/P` read globals and CLI-local index (stale vs UI/WiFi selects). WiFi link: `WifiCreds::save/clear` (321, 331), `ESP.restart()` (333). Nobody outside main.cpp calls `gGen` or `sweepSet`.

## 6. Reply state

STAT: `gGen.healthPoll`, `isRunning`, `g_rpm`, `gActivePattern->name_key`, `getInverted`, `g_sweep_mode`, `NvsStore::storedSchema/migratedFrom` (main.cpp:440-461). `tel.run` reads cached `gRunning`, not `gGen.isRunning()`.

## Summary

Shared behaviours with divergent validation: rpm, start, stop, invert, selBuiltin, selNamed, loadDsl, sweep, capStart, capStop, save. Dead MsgTypes: `MSG_SET_PATTERN`, `MSG_LOAD_TABLE`. Serial-only: LIST, DELETE, STAT, ISRCOST, STALLTEST, legacy opcodes, COMPILE.
