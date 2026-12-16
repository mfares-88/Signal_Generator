# Cycle 15 diff refuter: removal-completeness (saved by orchestrator)

Result: 0 critical, 0 major, 7 minor (stopped early on request; not checked: main.cpp switch dead branches, studio/, contracts/, Android docs).
Clean: removed names absent from src/ and lib/ (code and comments) except frozen reference, test_board test, board provenance comment; ctrl_msg.h and SweepCompression.h gone; old parsers gone (serial_cli.cpp 26 lines, cmd_dispatch.cpp 60); only the accepted wifi_link.cpp:88-135 scanner; no Serial in lib/ckp_gen; manifest/tests/pipeline clean; uncalled functions were already uncalled at 1659031; main.cpp:569,588,603 MSG_ log texts kept (I2).

- F1 — lib/sweep/Sweep.cpp:3 "See SweepCompression.h" points at a deleted header; not accepted in §15.4/§19; A8.1 will return 2.
- F2 — plan §15.4/§19/A8.1 say platformio.ini:61; the accepted stale comment is now at :64.
- F3 — G8 range list for architecture_overview.md misses :115-127 (MSG_* table), :145 (sweep_compression mermaid node), :471 (sendCtrlMsg); A8.1 regex sees 10 of 29 stale lines.
- F4 — wifi_link.cpp:88-89 comment says helpers mirror cmd_dispatch's scanner and cmd_dispatch has 4 allowed headers — both false now.
- F5 — test/pending/manifest_lines.txt stale duplicate; test/pending/ref_golden_check.cpp cited by test/app_golden.h:5 as proof but never run by loop C.
- F6 — plan A6.2 expects 0 but I2 forces 3; plan row uncorrected (G6 disclosed).
- F7 — _3.User-Verification-Instructions/6.Bench-verification-Steps.md:49 names lib/sweep_compression; tools/bench/README.md lacks serd.py `!hex`.
