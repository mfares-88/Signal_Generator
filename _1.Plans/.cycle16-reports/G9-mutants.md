# G9 mutation runs (scratch copies only)
64 variants: 62 killed; ME7 literal survived (equivalent: fake engine echoes the requested bit); ME3d own equivalent, discarded.
ME7b (persist raw val) killed by diff only (232 mismatches); unit row test_app_executor.cpp:211 cannot kill ME7 (val=1) -> fix F9.4.
Sanitizer/crash kills (not counted assertions): MR5 (UBSan), MS3 (ASan), MP1 (ASan; diff child_failures=241), M26b of plan 15 literal (Dispatch: test_app_dispatch segfault) -> F9.4 adds a counted row.
MW1-MW4 review: no defect.
MD1 verified (0 200 and 1 0 exit 2). ME17 done earlier (row + diff 239).
After F9 (orchestrator, scratch copy with .git):
- MG1 (xTaskNotifyGive removed): E8.10 calls=1 1 1 0 -> killed.
- MD2 (touch filter < 50 -> < 40): U5.9 dropped=1 added=4 -> killed.
- MQ1 (P11 removed): covered by the 2 P11 selftest rows, red before the code (F9.1 report).
Full per-mutant table: agent report in the orchestrator transcript (G9 mutation agent).
