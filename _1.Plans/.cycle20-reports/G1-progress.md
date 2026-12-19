# G1 progress (firmware-core), plan rev 4 (3d8ad82)

## Done (in the tree, not committed)
- Command.h: 13 new values (19..31, NetRetry last), NetArgs, ProfileCall fwd, CallStatus::Unsupported. test_cmd_contract: 42 checks pass.
- Net.h (+ Net.cpp): rev 3/4 enums (LinkMode+Fallback; NetErr+NoNetwork/AuthFailed/Aborted/ScanFailed; FallbackReason; StaFail+BeaconLost), LinkReport, NetScan.seq, NetState(started,timed_out), kNetPickup/RunTimeoutMs. test_app_net passes.
- NetExec.{h,cpp}: pickup 10 s / run 60 s timers, late result kept, scan->link->timers order, forget while busy, NetRetry. test_app_net_exec (62 checks), test_app_net_secrets (19) pass; mutants caught.
- Executor.{h,cpp}: OwnerOps +4 members (default null), ExecPorts +net +profile, Exec.net, profile calls (Unsupported without ProfileOps), forwarding of the 8 Net types. test_app_executor 138 checks pass; app_fake_host.h updated.
- ports: AppBus.h (reportLink/readLink/readNetScan/callFromLink), INetControl.h, IRecordStore.h (fwd-declares rec types), IPackFile.h. ports purity passes.
- ProfileCmd.h incl. rev 3 members (Busy, PlayerLimit, slots, q_units, player).
- contracts/protocol.json (19 errors, player members), protocol/{README,reference_protocol,check_protocol}, fixtures/protocol (266 rows, 68 board rows per transport), profile_store README + packs. Rows C.1 (new_values=13), L.1, L.2, K.1-K.3 ok.
- Manifest: test_cmd_contract, test_app_net, test_app_net_exec, test_app_net_secrets, test_protocol_reference, test_protocol_schema.

## Done (rev 4)
- NetFsm.h/.cpp and test_app_net_fsm.cpp written to §21.2: 64 cases, 119 checks, illegal_actions=0, busy_stuck_cases=0 (24 seeds x 10,000 events + 60 s of ticks); 6 mutants caught (no join deadline, ApOff with client, stale GotIp accepted, auto-join in Fallback, no scan deadline, grace restarted). Manifest line added. Net.h: ScanFailed=11, BeaconLost=4.

## In progress
- Loop C in an isolated copy (scratchpad iso2), then rows, loop D, loop A.

## Remaining
2. Loop C (run in an isolated copy if others edit tracked files: tools/run_pipeline.sh fails with "modified tracked files").
3. Rows C.1, L.2, L.3, N.1, N.2. 4. Loop D (flock), ISR rows. 5. Loop A.

## Last rows
C.1 new_values=13; L.1 errors=19; L.2 rows=266 rows_board_ws=68 rows_board_tcp=68 schema_violations=0; P.1 foreign_includes=0 virtual_words=0.
Loop C (isolated copy, before NetFsm): all tests passed except test_app_net (fixed afterwards: constant names).

## Final (G1 complete against rev 4)
Loop C PASS 59/59 (isolated copy of the tree, because run_pipeline.sh fails when others edit tracked files during its run); loop D PASS image=1637840 ram=75152 warnings=0 (image_delta 1888, ram_delta 544); loop A PASS scenarios=12 pool_peak_pct=47.
ISR: onAlarm 403754d0 size 0x7a, .iram0.text 83071; K.4 core_syms=0. Rows C.1 new_values=13, L.1 errors=19, L.2 rows=266 board 68/68 schema_violations=0, N.1 and N.2 all keys, P.1 0/0.
