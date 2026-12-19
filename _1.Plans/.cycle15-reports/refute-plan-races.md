# Cycle 15 plan refuter: ownership-races (saved by orchestrator)

Holds: D7 sync call (one caller, bounded delivery, one binary semaphore; no deadlock, F13 ui_update_* spin-lock only ui_lvgl.cpp:1108-1140); I7 text ownership on queue; D15 leaves no consumer of _last_error after apply/setRpm/start/stop (only begin() at main.cpp:1035, before sweepInit :1043); onAlarm: no member/vptr change; no same-gate file overlap.

Result: 1 major (plausible), 7 minor.

1. MAJOR (plausible) — §6.2/§6.6 G6; wifi_link.h:33, wifi_link.cpp:366,378-385: `activePatternKey()` returns const char* used after 8 more hook calls; if G6 serves it from a stack-local AppState copy, tel `pat` dangles. Plan does not say where the copied key lives; no gate covers tel (W1 open).
2. minor — §6.6 rule (3), main.cpp:1058-1066: queue created but managerTask creation fails → LOAD/DELETE/s delivered, wait on `done` with portMAX_DELAY forever → loop task (LVGL, serial) dead. E1 covers only "cannot be delivered".
3. minor — I9 false: wifi_creds.cpp:39-52 writes NVS via Preferences from wifi_link task (provision/forgetWifi). A6.3 cannot see it.
4. minor — §6.7 D15: (a) setRpm silent-failure branch (_table==nullptr/_slot_count==0, TableCkpGenerator.cpp:513) has no _last_error write; setRpmR return unspecified; must reproduce main.cpp:549-557 output. (b) enter() is bool and writes _last_error before the lock (:337-338); `if(!enter()) return _last_error;` re-reads the unprotected word (benign today).
5. minor (plausible) — D9/§6.6: Settings (manager-owned) vs AppState two copies; plan only says commit to bus at g_* write sites. If Settings is only filled at boot, serial `s` → saveAll writes stale values over newer NVS (e.g. after RPM 2000 + debounce). No gate checks NVS after `s`.
6. minor (plausible) — D8/§6.6 (1): state mutex shared by manager (core 1, prio 3) and wifi_link (core 0, prio 1); inheritance lifts only to 3, below lwIP/WiFi driver → manager latency (not signal timing).
7. minor (pre-existing, now frozen into contract) — §6.1 SelectNamed "stable pointer … never freed" false for captured_* keys (static s_cap_keys[4][32] ring, main.cpp:781-786); findByKey in adapter task over unsynchronised s_user[] (PatternLibrary.cpp:63-67,78-80,116-119); ui_get_active_pattern_for_wave (main.cpp:153; ui_lvgl.cpp:1933,2048) hands LVGL a scratch DSL table the manager frees in cleanupScratchDsl (main.cpp:176-183).
8. minor (plausible) — §5/§7 G4 ∥ G5: shared working tree not stated; G4's loop D build may compile half-edited ui_lvgl.cpp.
