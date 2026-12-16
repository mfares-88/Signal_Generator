# Cycle 16 plan refuter: protocol-parity (saved by orchestrator)

Result: 3 major, 3 minor (read only).
1. MAJOR — §6.10 DslOps/CaptureOps/DiagOps bound in src/exec_ports_esp.cpp, faked on host; §6.11 test_app_executor_diff compares port calls only → D9/D10/ISRCOST logic compared to nothing. E.g. adopt() forgetting unregisterUser("scratch_dsl"): registerUserPattern refuses duplicate (PatternLibrary.cpp:56-61), dropPrevious frees the old table, SELECT scratch_dsl answers OK while freed PSRAM plays; bench S5 checks only OK; only user gate P5 sees it.
2. MAJOR — STAT nvs=/from=/stk= have no source in the frozen executor contract (LogArgs has 5 slots; SettingsOps lacks storedSchema/migratedFrom; no stack port); main.cpp:462-476; S1 masks stk=.
3. MAJOR — E8.1 (RE_MGR \bgGen\.) forces tel hooks wlEdgeCounter/wlCycleDurationUs (main.cpp:971-972) onto a new source, contradicting §6.6 item 7; outside the diff range; C15-S2 has no tel frames; S4 NOT-RUN → wrong tel edge/cycUs undetected.
4. minor — D10 changes SELECT captured_* replies after a 5th capture (t1/t2 swap between OK and ERR unknown key; STAT pat= changes) contrary to B-4 "replies unchanged"; no row covers it.
5. minor — storage log port: Serial.println writes \r\n (Print.cpp:168-169); ILog adds none; [LittleFS] smoke test / [NVS] flash needs erase lines (LittleFSInit.cpp:29-79, NvsStore.cpp:173) can lose \r; RE_LOGFMT excludes them; S1 has no boot; S3/S7 compare only [NVS] loaded.
6. minor (plausible) — setup() outside frozen range → execBoot golden-only; managerTask for(;;) with locals and function-local statics (s_cap_keys/s_cap_idx, rej* state) cannot be reset per stream → false mismatches or narrowed streams (A6 not attempted).
Not a finding: D9 does not change SELECT scratch_dsl reply.
