# FW2 progress (platform-esp)
- Base: HEAD 6ce1197 (FW1). Build copy: /home/mfares/.cache/sg-c20/fw2 (main + git HEAD for lib/ui_lvgl, ui-lvgl edits it).
- No flash, no serial port opened.
- Files: lib/wifi_link/wifi_link.{h,cpp}, lib/wifi_link/link_sessions.{h,cpp} (new), src/app_bus.cpp, src/app_bus_owner.h.
- Stop-rule input (orchestrator, bench c20-W Sta): low_int 95,124 > 60,000: no architect ruling needed.
## Design decisions
- One link client in total (orchestrator instruction, cut C-FW1 form): one connection slot; a TCP accept or a
  completed WebSocket handshake (101) replaces it. A WebSocket upgrade waits in a separate pending slot, so a refused
  Origin (403) or a bad upgrade does not drop the connected client.
- app_bus::callFromLink with its own semaphore s_link_call_done; app_bus_owner::beginLink(task) records the link task.
  src/ is not on a library's include path (piolib.py ProjectAsLibBuilder adds include/ and src/ to the project env
  only), so wifi_link.cpp declares app_bus_owner::beginLink itself (a signature drift is a link error).
- caps.features.profile_play / phase from a new WifiLinkTelemetry hook profilePlay (null -> false); FW3 binds it.
- PSRAM block per connection (session, decoder, line, record, reply, WS assembly); no PSRAM -> protocol 1 on TCP
  only with a 256-byte internal line buffer (D-L19).
- WebSocket output: frames assembled up to their "\n" (scanRes is written in pieces), invalid UTF-8 bytes replaced by
  '?' before a text frame goes out (a browser closes on invalid UTF-8; station and scanned network names are raw bytes).
## Log
- Code written (main tree): app_bus callFromLink + s_link_call_done + beginLink; link_sessions.{h,cpp} (new);
  wifi_link.h profilePlay hook; wifi_link.cpp rewired (socketEmit -> link_sessions::emit, legacyFrame/greet/hello2,
  beginLink at task start, stack 12,288, mDNS TXT proto=2 ws=3334, mem: line on connection count change).
- Next: build copy ~/.cache/sg-c20/fw2 = HEAD (01961d8) + my six files; loop D, loop C, rows FW.1, W.1, W.10, SIZE, ISR.
- Build copy synced to HEAD 01961d8 + my files. Loop D build 2: PASS image=1,712,592 ram=77,752 warnings=0.
  SIZE ram_delta=3144 fw_room_ram=2248 image_delta=76640 (report line 76,048 exceeded by 592; limit 98,304)
  fw_room_image=21664. ISR.3 onAlarm 403754d0 0x7a; ISR.4 .iram0.text 83071; onAlarm bytes sha256 = FW1's.
  FW.1 decl=1 link_sem_distinct=1 shared_sem_in_link_call=0 call_body_same=1 link_call_users=link_sessions.cpp.
  W.1 pw_log_statements=0 later_files_scanned=4; W.10 wifi_link_calls=0 calltype_profile=5; K.4 core_syms=182.
- PSRAM block (xtensa sizeof, before union/shrink): 21,827 B; after union of line/message buffers and a 2,560 B
  assembly: about 16.7 KB -> PSRAM at link start about 241 KB (report line 232,000, limit 262,144).
- Loop C: PASS 67/67 (build copy, HEAD 01961d8 + FW2 files). graphify update: NOT-RUN (graphify not installed).
- FW2 complete: not committed, not flashed.
## Correction (orchestrator): C-FW1 not applied
- Contract §6.5: one client per port (TCP 3333 and WebSocket 3334 together); a new client replaces only its port's.
- Rework: two slots, a session each; per-slot persistent state (TCP line, WS message/decoder) own buffers; transient
  buffers (read chunk, session line copy, record, reply, frame) shared: one task, one request at a time, and the task
  is blocked (not serving the other slot) while callFromLink waits. Replies go to the requesting slot; unsolicited
  frames (tel, link on a change, scanRes, scan failure) to every connected client.
- Two-slot code written; PSRAM block sizeof (xtensa) 21,144 B -> PSRAM at link start about 245,500 B
  (FW1 ~224,400 + 21,144): report line 232,000 exceeded (deviation), limit 262,144 holds. Rebuilding.
- Build 3 (two slots): loop D PASS image=1,713,216 ram=77,808 warnings=0. SIZE ram_delta=3200 fw_room_ram=2192
  image_delta=77264 (report line 76,048 exceeded by 1,216: deviation; limit 98,304 holds) fw_room_image=21040.
  ISR.1/2 0, ISR.3 onAlarm 403754d0 0x7a, ISR.4 83071, onAlarm sha256 = FW1. FW.1/W.1/W.10 as before (all clean).
- Loop C: PASS 67/67 (build 3). FW2 (corrected, one client per port) complete: not committed, not flashed.
