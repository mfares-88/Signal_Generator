# G-R2 fix progress (platform side)
- Base: HEAD e336098 (c20-FW). Build copy: /home/mfares/.cache/sg-c20/gr2fix (git archive HEAD + my files; .pio from fw3).
- Files: lib/link_fw/*, lib/wifi_link/*, src/app_bus.cpp, src/app_bus_owner.h, src/main.cpp. Not core/. No flash, no commit.
## Plan
- storage F2, parity F1/F2/F3/F7, races F-R1/F-R2. Record parity F4/F5/F6 as not fixed (contract/architect).
## Log
- Code written (main tree): store_fw (tmp removed before the room check, room rule = free + pack, reduced limit
  instead of off, compile buffer kept with the store off, storeFwMaxBytes), player_table (owner-published active
  flag + playerTablePublish), app_bus/app_bus_owner (admit: profile types only via callFromLink; call() body
  untouched for rows FW.1/W.10), main.cpp (admit, publish after item/tick/boot), link_sessions (reply tokens,
  replyRoom, emitReply, WS too-large backstop ack, caps player/slots only with a player, store_bytes = limit in
  force), wifi_link (scanRes bounded to the requester's room, sent to the requester only; scan-failed ack too).
- Core coordination: firmware-core adds optional rec::FileOps::noSpace (storage F3). Not bound here (absent at
  HEAD); follow-up: PackFileLfs tracks errno ENOSPC on append/sync and fileOpsOf binds noSpace.
## Status (turn-limit checkpoint)
- DONE in code: storage F2 (tmp removed before room check; rule room = free + pack; reduced limit, off only for an
  empty pack below 16,384 B); parity F1 (scanRes bounded to kWsMsgMax on WS, TCP all rows; WS backstop error ack
  instead of a silent drop); parity F2 (compile buffer kept with the store off: compile of a record works as verbOn
  offers it, compile by key -> UNSUPPORTED); parity F3 (caps player/slots only with a player); parity F7 (scanRes and
  its scan-failed ack to the requesting connection only: contract lists scanRes as the reply of scan); races F-R2
  (owner-side admit; call() body untouched, FW.1/W.10 call_body_same=1); races F-R1 (owner-published active flag).
- NOT fixed here (contract/architect): parity F4 (BAD_FRAME before caps), F5 (engine-error mapping), F6 (WS replace).
- Loop D build 1: PASS image 1,714,864 ram 79,408 warnings 0; SIZE ram_delta 4,800 fw_room_ram 592 (-24 B),
  image_delta 78,912 fw_room_image 19,392 (-1,056 B). ISR.1 0, ISR.2 0, ISR.3 onAlarm 403754d0 0x7a, ISR.4
  .iram0.text 83,071, onAlarm bytes sha256 1596709c0f118392 (= FW3 ELF). FW.1 call_body_same=1 (comment in
  app_bus_owner.h matched link_call_users; reworded after build 1, comment only). W.1 pw_log_statements=0.
  W.10 call_body_same=1 calltype_profile=5. Room rule scratch harness 13/13.
- Pending: loop C, loop B, loop D rebuild after the comment rewording, FW.1 re-run.
## Final (build copy = HEAD e336098 + the files above; main tree files identical, cmp checked)
- Loops C+D run 2: LOOP C PASS 67/67; LOOP D PASS image 1,714,864 ram 79,408 warnings 0 (same figures as build 1).
- SIZE fw_room_ram 592, fw_room_image 19,392. ISR.3 403754d0 0x7a, ISR.4 83,071, onAlarm sha256 1596709c0f118392.
- FW.1 decl=1 link_sem_distinct=1 shared_sem_in_link_call=0 call_body_same=1 link_call_users=lib/wifi_link/link_sessions.cpp.
- W.10 wifi_link_calls=0 call_body_same=1 calltype_profile=5 calltype_report=0 busy sites 1/4/1/0/2. W.1 pw_log_statements=0.
- Loop B run 1 NOT-RUN (studio deps missing in the copy); node_modules copied from fw3; run 2 PASS editor+link
  fixtures 648/648 tests 86/86 proto_ws 195/195 proto_tcp 196/196 link 51/51 verbs 9/9.
- Hardware-deferred: WS scanRes with many networks, store room rule on a crowded partition, temp recovery after a
  power cut in compaction, profile.status vs UI pattern change, admit refusal (no UI issuer exists).
