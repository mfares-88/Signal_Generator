# G1b progress (firmware-core)
- Private copy: /home/mfares/.cache/sg-c20/g1b (sync: /home/mfares/.cache/sg-c20/sync.sh)
- Order: (1) player/exec tests red -> code; (2) R-L1; (3) R-L3; (4) R-L5 rename; (5) loops/rows.
## Done
(none yet)
- Item 1 DONE: execPlayTable/execProfileActive (Executor.h/.cpp, handle tag, no Exec field), test_app_executor 162 checks; app_profile Player.playTable/active + Config.tables[2], test_app_profile 204 checks; mutants caught (profileActive, no swap). A-FW2 shown by test (engine received the caller pointer).
- Item 2 (R-L5) DONE in tree: namespace link -> linkp in core/link_proto, sim/device, test_link_base64/session; sysio.{h,cpp} kept (comment updated). Loop B still to run.
- Item 3 (R-L1) DONE: decodeProfile already rejects bad UTF-8 names (BadText) -> shown by test; plus jstr now writes bad bytes as � (defense for a host name callback); take() in test_link_session checks every frame with an independent strict UTF-8 checker. Red before (14 failures), green after.
- Item 4 (R-L3) next.
- Item 4 (R-L3) DONE: contracts/protocol.json framing.max_members=16 (+counts text), check_protocol.py (schema: must be 16, c2d frames declare <= it, fixture client frames <= it; red before json edit), reference_protocol.py (MAX_MEMBERS read from json, first-16 parse, 3 anchors; red before parse), README line, test_link_session testMemberLimitIsTheContract (code kMembers == contract). Both python checks: reference rows=266 failures=0, schema_violations=0.
- Individual tests green in private copy: test_app_executor 162, test_app_profile 204, test_link_session 28653.
## Remaining
- Full loop C, rows C.1 L.2 L.3 L.4 N.1 N.2 P.1 K.4, loop B (all in /home/mfares/.cache/sg-c20/g1b), final JSON.
## Final (G1b complete)
Loop C PASS 67/67; loop B PASS (proto 195/195, 196/196, link 51/51, 86/86); loop D PASS image=1671920 ram=77704 (K.4 needs it); rows C.1 new_values=13, L.2 rows ok schema_violations=0, L.3 manifest 67, L.4 codes_untested none, N.1 leaks 0, N.2 illegal 0, P.1 0/0, K.4 see report. All in /home/mfares/.cache/sg-c20/g1b. Not committed.
