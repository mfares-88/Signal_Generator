# Scout: rulings on parity F4/F5/F6, 2xB heap check, store size rule, WS TOO_LARGE

Read-only. Nothing built or modified. Worktrees: main = 00.Signal_Generator (branch claude/loving-bell-nf5984, HEAD 99a0919); P4 = 00.Signal_Generator-c21P4 (claude/c21-P4, 9b4c028).

## 1. Parity F4, F5, F6 (cycle 20 FW parity refute)

Where discussed:
- .cycle20-reports/diff-refute-FW-parity.md:21 "F4 minor — an over-long TCP line gets BAD_FRAME before caps, which contradicts ruling R-L2"
- .cycle20-reports/diff-refute-FW-parity.md:26 "F5 minor — the FW3 engine-error mapping is not in the contract and has no test"
- .cycle20-reports/diff-refute-FW-parity.md:31 "F6 minor — replacing the WS client works differently on the board and in the sim"
- .cycle20-reports/GR2fix-progress.md:22 "NOT fixed here (contract/architect): parity F4 (BAD_FRAME before caps), F5 (engine-error mapping), F6 (WS replace)."
- .cycle20-reports/GR2fix-progress.md:5 "Record parity F4/F5/F6 as not fixed (contract/architect)."
- 20.Link-Protocol-WiFiSettings_plan.md:2067 (G1-b) "Ruling R-L2: accepted and D-L2 amended. Before `caps` the connection is a protocol-1 connection ... `UNKNOWN_VERB`, `BAD_FRAME` and `BAD_ARGS` are sent only after `caps`."
- Note: the parity F4 is a separate item from the W-races F4 (diff-refute-W-races.md:41) and the protocol-refute F4 (.cycle20-reports/plan-refute-ownership-races.md:5); those are not this topic.
- No F5/F6 match in plan-refute-protocol-parity.md (grep found none for F4-F6 there); the file has no parity F4-F6 entries.

Issue: F4 = a protocol-1 TCP client sending a line over 2,048 B gets BAD_FRAME before caps, against R-L2. F5 = engine errors mapped to BAD_ARGS / PLAYER_LIMIT / UNSUPPORTED with no contract text or test. F6 = WS replacement differs on board (old client kept until 101) and sim (replaced on accept).

Options written down: none written for F4, F5 or F6 in any file. Only the finding text.

Decision/implementation: none found. GR2fix-progress.md:22 records them as not fixed, "contract/architect". The commit 1145053 message names the parity fixes F1, F2, F3, F7 and not F4-F6.

Assessment: OPEN (still awaiting architect). Evidence: GR2fix-progress.md:22; code still has the pre-R-L2 path, not re-checked in detail (see below).
- Spot-check: lib/wifi_link/link_sessions.cpp:277-282 (WS TOO_LARGE backstop, parity F1 fix) is present; no F4/F5/F6 change found in the commit list.

## 2. "2xB" heap check (P4 port check)

Where discussed:
- Commit 9b4c028 message line 7: "Orchestrator rulings: uiRuntimeLock(0) on P4 waits up to 1 tick ...; port check 2xB (error paths free all buffers). F26 accepted (library bug, pre-flight guards)."
- Code boards/waveshare_p4_10in/display_waveshare_p4_10in.cpp:224-226 "The check / is placed at 2 x B, half-way, not at 3 x B: f0 and f1 are global free sizes, and another task"
- Code line 230: `if (disp == nullptr || f0 < f1 || (f0 - f1) < kPortCheckBytes) {`
- Plan 21.P4-IDF-Port_plan.md:839 (OR-F2) "heap-drop check after the call; on the error path the board returns false **and keeps the lock for ever**" (plan text predates the 2xB choice; it says no number).
- .cycle21-reports/architect-progress.md:65 "OR-F2 (heap check, hold kept)".

Issue: the port check compares free internal DMA heap before/after the display port allocation; the drop threshold must lie between "below B" (failure) and ">= 3 x B" (success). Question was where the threshold sits.

Options written: the plan leaves the threshold unnamed. The code comment gives the choice: 2 x B, versus 3 x B, with the reason that a concurrent free between f0 and f1 could give a false failure.

Decision: DECIDED and IMPLEMENTED by orchestrator ruling in commit 9b4c028 (message line 7) and code at line 226/230. Assessment: decided + implemented. Note: the plan (21.P4 §19 row OR-F2, line 839) was not updated to the 2xB number; the ruling lives in the commit and the code comment only. Also the on-error "keeps the lock for ever" in the plan text is a separate open item not checked here.

## 3. Store size rule

Where discussed:
- 20.Link-Protocol-WiFiSettings_plan.md:118 (D-L18) "`max_bytes` ≤ 40 % of the store's space; simulator and planned board limits 262,144 bytes and 1,000 records"
- 20.Link-Protocol-WiFiSettings_plan.md:433-434 "**A compaction needs up to `max_bytes` of free space beside the pack, so a platform sets `max_bytes` to at most 40 % of the space it gives the store** (M-1)."
- 20.Link-Protocol-WiFiSettings_plan.md:1311 (D-L23) "The store is enabled only when the file system has at least 589,824 free bytes (2 × 262,144 + 65,536) at boot"
- 20.Link-Protocol-WiFiSettings_plan.md:1499 boot line "gives `t − u` ≥ 589,824"
- GR2fix-progress.md:15-16 (storage F2): "rule room = free + pack; reduced limit, off only for an empty pack below 16,384 B"

Issue: the store needs room for compaction beside the pack; a too-large max_bytes or a small file system can damage the store.

Options written: the 40 % cap (D-L18/line 434); 589,824 B boot threshold (D-L23); the storage F2 room rule (GR2fix-progress.md).

Decision: DECIDED in docs (D-L18, D-L23) and IMPLEMENTED per GR2fix-progress (storage F2 fix in commit 1145053). Assessment: decided + implemented in code per the progress note; code not re-verified here. Two rules overlap (40 % of store space vs. room = free + pack, reduced limit); no document reconciles them explicitly.

## 4. WS TOO_LARGE

Where discussed:
- .cycle20-reports/GR2fix-progress.md:17 "parity F1 (scanRes bounded to kWsMsgMax on WS, TCP all rows; WS backstop error ack instead of a silent drop)"
- lib/wifi_link/link_sessions.cpp:277-279 "A message larger than kWsMsgMax is never dropped in silence (G-R2 parity F1): it is replaced by an error ack ... with code TOO_LARGE. No frame of this firmware reaches the limit today"
- lib/wifi_link/link_sessions.cpp:282 kTooLarge2 with code TOO_LARGE
- core/link_proto/Session.cpp:35 and :203 TOO_LARGE for the protocol-2 path
- 20.Link-Protocol-WiFiSettings_plan.md:594 closed list of 18 codes includes `TOO_LARGE`
- .cycle20-reports/acceptance.sh:131 ERR_CODES includes TOO_LARGE

Issue: a WS message over kWsMsgMax was silently dropped (parity F1).

Options written: the code comment gives the choice: error ack without id in protocol-1 form (err text only) or protocol-2 form (with code TOO_LARGE).

Decision: IMPLEMENTED in commit 1145053 ("WS scanRes bounded to one message + TOO_LARGE backstop (no silent drop)") and link_sessions.cpp:277-282. The "No frame reaches the limit today" comment means it is a backstop, not tested by a frame that reaches it (unverified: no test found for the backstop; not searched further).

## Summary table

| Topic | Status | Evidence |
|---|---|---|
| F4 (BAD_FRAME before caps) | OPEN | diff-refute-FW-parity.md:21; GR2fix-progress.md:22 |
| F5 (engine-error mapping) | OPEN | diff-refute-FW-parity.md:26; GR2fix-progress.md:22 |
| F6 (WS replace) | OPEN | diff-refute-FW-parity.md:31; GR2fix-progress.md:22 |
| 2xB heap check | DECIDED + IMPLEMENTED | commit 9b4c028 msg line 7; display_waveshare_p4_10in.cpp:226,230 |
| Store size rule | DECIDED (docs) + IMPLEMENTED (per progress note) | plan 20 :118, :434, :1311; GR2fix-progress.md:15-16 |
| WS TOO_LARGE | IMPLEMENTED | commit 1145053; link_sessions.cpp:277-282 |

Searches with NOTHING FOUND: "F4/F5/F6" parity decisions in plan-refute-protocol-parity.md; "2xB" in cycle-21 reports other than the architect and commit text; topic terms in 2026-12-19-session-a-assessment.md (grep for F4|F5|F6|2xB|store|TOO_LARGE|ruling: no match); "2xB" in old-session-task-outputs (no match); "store size" as a phrase (no match).
