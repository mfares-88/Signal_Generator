# G9 refuter — behaviour parity lens (partial: turn limit)
No critical/major.
- minor (plausible, unreachable today): Executor.cpp:563 execBoot re-copies `loaded` over settings after the manager task exists; a settings-writing command in the gap would be undone in memory. Orchestrator check: no task is created in boards/ or lib/ui_lvgl (grep xTaskCreate/lv_timer_create = 0); ui_task_handler runs from loop() only (main.cpp:244); CLI/WiFi start after execBoot. Unreachable on this board; recheck at Phase 2/P4 (plan A16).
- minor: Exec tick-private fields now in static gExec shared with setup(); today setup() writes none of them after task start. Future-write hazard only.
Clean: all 18 command cases vs B5, text-free balance, tick order, PatternDesc snapshot equivalence, AppState commit, error texts, log buffer sizes (no truncation), CR LF, boot log order and port install order, null-clock unreachable, first UI values, NDJSON hooks, STAT fields (stk lower, acknowledged in plan).
Not done: host line-width harness; frozen16 shims vs B5; serial_cli/wifi_link (unchanged).
