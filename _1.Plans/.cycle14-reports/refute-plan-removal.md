# Refuter (removal-completeness) on plan 14 — sweep not broken by removal
1. MAJOR §8.4 A4.2: unattainable at B4 — hits in CkpGenerator.h:75,81,82, TableCkpGenerator.h:73,106 (lib/ckp_gen frozen until G5; A4.2 not re-run after G5); TableCkpGenerator.cpp:514 "compression task" comment inside onAlarm frozen byte-for-byte by I1/A5.1 and not in residue list; six `// lib/sweep_compression/...` path header lines (NvsStore.*, LittleFSInit.*, PatternStorage.*; LittleFSInit/PatternStorage unowned).
2. MAJOR A4.2 filter `grep -v 'SweepCompression\.\(h\|cpp\)'` hides all 53 hits in SweepCompression.* (currentCrankAngle, sweepCompTask, header comments :3-6, :55-63); A3.3 doesn't catch them.
3. MAJOR: no gate catches leftover MsgPayload::comp member (ctrl_msg.h:46-52), cmd_dispatch.cpp:24, cmd_dispatch.h:9 verb list, serial_cli.h:12 COMP usage.
4. minor A2.3: ui_lvgl.cpp:2069 "compute" false positive; :514 "Used by Sweep/Comp" not in 6.11 list.
5. minor: comments TableCkpGenerator.h:106, NvsStore.h:19, :23-25, :148 not in any edit list.
6. minor: docs uncovered: architecture_overview.md (~20 refs), 6.Bench-verification-Steps.md:94-96,171,182, 12.Phase0 guide:137.
7. minor R-3: bench uses SWEEP modes 0/1 only; LOG never benched; WAYPOINT unreachable (waypoints always nullptr main.cpp:484,:797). Proof claim overstated.
