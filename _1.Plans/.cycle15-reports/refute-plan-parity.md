# Cycle 15 plan refuter: protocol-parity (saved by orchestrator)

Result: 2 major, 4 minor.

1. MAJOR — §6.10 test_app_dispatch_diff, D18: all 200,000 random streams are serial and exclude `{`; the cmd_dispatch (WiFi ack) port is compared only on the hand-written corpus. E.g. old typeIs decodes escapes before comparing (getStr into t[24], cmd_dispatch.cpp:78-112): `{"t":"\start"}` acks start and queues MSG_START. §6.3 jsonTypeIs says only "compares first 23 chars"; a raw-compare port would differ undetected. Drop-count comparison on JSON path also uncovered.
2. MAJOR — §6.3 scanU32 "'-' negates modulo 2^32 after saturation", V1, X1: strtoul overflow gives ULONG_MAX without negation. `RPM -99999999999`: today 0xFFFFFFFF → clamp 6000, R prints 6000; spec gives 1 → clamp 100. Same for SWEEP fields. Diff streams exclude >2^31; test_app_text would pin the wrong value; bench N1-N4 test positive overflow only. VERIFIED on glibc (strtoul/sscanf %lu → ULONG_MAX, errno 34); newlib plausible (BSD strtoul sets acc=ULONG_MAX before neg), source not checked.
3. minor — D7/§6.6/E1: today LOAD with full queue replies `ERR queue full` and applies nothing; after G6 call(ReadUserDsl) waits for a slot and for the manager to drain the FIFO, so submit(LoadDsl) succeeds → `OK`, DSL applied. `s` saves post-drain values. Not in E1; diff-test fake call ignores queue faults.
4. minor — §6.6 ReadUserDsl: 2 KB heap buffer before existence check → `ERR oom` instead of `ERR no such pattern n` (or `OK`) under heap pressure; today stack buffer, existence first (serial_cli.cpp:171-177).
5. minor — §6.4 reply table for DELETE (`OK` · `ERR not found`) lacks the E1 `ERR queue full` reply; D7 table same.
6. minor — K10/D6: late (post-2 s timeout) r/S/c payload bytes reach the classifier today (M5 pins it); a 0x7B byte now opens JSON mode and swallows bytes up to LF. Not covered by J7-J9 or diff alphabet.

Checked fine: dead MsgType removal invisible on wire; link frames stay in wifi_link.cpp (handleLinkFrame before cmd_dispatch, :410-414), fall through on serial; tel mapping (mask 0x01 no pattern, pat "", keys ≤63); STALLTEST/START/STAT trap pinned (Q/T rows, M1-M3, M10, M30); 274-byte reply buffer suffices.
