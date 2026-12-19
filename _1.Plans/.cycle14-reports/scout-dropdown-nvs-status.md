# Scout: dropdown sync, NVS schema, status output (Cycle 14)
Source: scout agent, read-only (partial; NOT CHECKED items marked). Line numbers at 6c16d3d.

## Dropdown sync (src/main.cpp)
- MSG_SET_PATTERN (legacy index) :~300-331: ui_update_pattern only when idx!=requested (:327) or failure (:329).
- MSG_SELECT_BUILTIN :371-395: ui_update_pattern(gPatternIdx) on success (:388) and failure (:390).
- MSG_SELECT_NAMED :397-421: NO ui_update_pattern; gPatternIdx NOT updated -> dropdown stale.
- MSG_LOAD_DSL :424-456 and MSG_LOAD_TABLE :458-~480: no refresh (no builtin index).
- Boot :835 calls once.
- Senders: touch dropdown -> MSG_SELECT_BUILTIN (ui_lvgl.cpp ~1020-1040, ~208-219); serial S/X and SELECT -> MSG_SELECT_NAMED (serial_cli.cpp ~319-350, 129-145); WiFi selBuiltin -> SELECT_BUILTIN (cmd_dispatch.cpp:231); selNamed -> SELECT_NAMED (:243); loadDsl (:259).
- ui_update_pattern(uint8_t) ui_lvgl.cpp:1171-1176 sets pending value under s_ui_mux (portMUX spinlock :256); consumed in apply_pending_updates (:1278, :1319-1328) from ui_task_handler (:1364-1368) called in loop() main.cpp:842-843. Map s_pattern_dd_to_builtin[] (:131, built :1540-1571); no match -> no change. Custom/DSL patterns have no row.
- No UI message queue; gCtrlQ (main.cpp:107, :753, depth 16) feeds managerTask (:284). UI sync = pending flags + spinlock; LVGL touched only on LVGL thread.

## NVS schema (lib/sweep_compression/NvsStore.*)
- SCHEMA_VERSION = 1 (NvsStore.h:39); namespace "siggen" (.cpp:38).
- Keys (.cpp:42-56): schema_ver u8, pattern_key str, rpm u32, invert_mask u8, sweep_low u16, sweep_high u16, sweep_mode u8, sweep_int_us u32, comp_en u8, comp_cyl u8, comp_thresh u16, comp_peak u8, comp_dyn u8.
- Load (.cpp:183-212): absent -> write SCHEMA_VERSION (:191); equal -> no-op; older -> migrate() (:145-150, empty stub) then write (:200); newer -> log "using defaults", does not write.
- Bench fact: board holds schema v2; values still load (log line is misleading).
- v2: NOT FOUND in git history (only d6d5eb3 introduces =1). Source unknown (likely a pre-repo or out-of-tree build).
- NOT CHECKED: loadAllToGlobals() details (.cpp:390-~410).

## Status output
- No periodic serial status line; no STATUS command; serial replies are OK/ERR only.
- WiFi tel frame every 125 ms (wifi_link.cpp:51, :497-500, buildAndSendTelemetry :360-381): {"t":"tel","rpm",...,"baseRpm",...,"run",...,"pat",...}. Stall flag fits as an extra tel field.
- NOT CHECKED: tel fields after "pat"; which task runs serialCliPoll.

## Tooling
- graphify can be run from scratch venv: /tmp/claude-1000/s/377718741454/scratchpad/gvenv/bin/graphify (query only).
