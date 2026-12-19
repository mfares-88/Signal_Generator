# refute-keyfix-contracts (lens: contracts, layering, callers)

Scope: working tree vs HEAD b1a35b5, files core/app_profile/AppProfile.{h,cpp}, core/rec_store/PackStore.{h,cpp}, callers.
Read-only; nothing built or edited. Only extra runs: test/check_core_purity.py and a 5-line aggregate-init snippet in the scratchpad.

## Result: 0 critical, 0 major, 3 minor. No contract break found; no caller broken.

### Checks (actual results)
- `python3 test/check_core_purity.py`: core-purity 62 files, 0 violations (selftest 103/0). Includes in the four files are only <string.h>, <stddef.h>, <stdint.h> and core/ headers. No #if/#ifdef in them.
- Callers of app_profile::State/Config/Player: lib/link_fw/store_fw.{h,cpp}, sim/device/device.{h,cpp}, test/test_app_profile.cpp, test/test_link_session.cpp. State is only embedded and init()ed (init memsets the whole State, AppProfile.cpp:207), so the 128-byte `lent_key` growth is safe. store_fw allocates Ctx with heap_caps_calloc in PSRAM (store_fw.cpp:90), so no static-RAM impact. Config and Player are not changed.
- Only one caller supplies `playTable`: lib/link_fw/player_table.cpp:34. It already copies the key into its own `key[2][64]` (player_table.cpp:22-47) and never reads `t.key` after execPlayTable. So the new core copy is a second, redundant copy, not a semantic change. Executor.h:280 ("key and slots stay valid until the next execPlayTable") is now honoured by core itself. Layering is unchanged: app_profile -> app_core only.
- FileOps gained a trailing member with a default initializer (`noSpace = nullptr`). Callers: sim/device/device.cpp:240 positional brace-init of 8 values; lib/link_fw/pack_file_lfs.cpp:137 (default-init then assign); test/rec_ram_file.h. Positional init of an aggregate with an NSDMI needs C++14. Snippet check: g++ -std=c++17 -Wall -Wextra compiles with no warning; -std=c++11 fails. Builds use C++17 (sim CMake 17, run_pipeline -std=c++17) and pioarduino 55.03.313 (Arduino-ESP32 3.x, gnu++2b; not read from the toolchain, so plausible). No C++11 consumer found.
- The wire protocol and ports/IRecordStore.h are untouched. `rec::Err` values are unchanged (Full already existed). `stats()` is unchanged. PackStore callers (link_sessions.cpp:115/128, Session.h) use only open/put/get/del/list/name/compact/stats, whose signatures are unchanged.
- claude/c21-P4 worktree (read-only git): HEAD 9b4c028, merge-base 6ce1197, older than b1a35b5. `git diff b1a35b5 HEAD -- core/rec_store core/app_profile` is empty, so those four files are identical there and a merge will not conflict textually. It calls the same APIs: store_fw.cpp (app_profile::init/exec/status, rec::open with fileOpsOf), device.cpp:240 positional FileOps, test_link_session/test_app_profile. All remain source-compatible (see FileOps note). That branch has no lib/link_fw/player_table.*; it has the playTable/slots_per_360 plumbing in core only. After a merge the core copy is the only key protection on that side until player_table lands; no break.

### Findings

severity: minor
where: core/rec_store/PackStore.h:28 (FileOps::noSpace) vs ports/IPackFile.h:1,19-20, lib/link_fw/pack_file_lfs.cpp:136-148, sim/device/device.cpp:240
scenario: A shared struct (rec::FileOps) gained an optional operation, but its port twin (ports::IPackFile, "the seven operations of rec::FileOps") has no counterpart and fileOpsOf does not bind noSpace, so on the board and in the sim a full file system still answers Io, never Full. The new Err::Full path (ioOrFull) is reachable only from test RamFile. This is a contract change that was not made through the architect/contract gate (architecture-contracts lists ports and app contract as gates; GR2fix-progress.md:13 records it as a "coordination" with a follow-up for PackFileLfs). Behaviour is backward compatible, so it is not a break.
evidence: read the three files; grep "noSpace" shows binding only in test/rec_ram_file.h. Verified.

severity: minor
where: core/rec_store/PackStore.cpp:12 (`Err openScan(PackStore* s);`)
scenario: openScan is declared and defined at namespace rec scope, not in the anonymous namespace and not in the header. It is an externally linked symbol rec::openScan that callers could declare themselves; it is internal plumbing that adds to the module's link-level surface (open() splitting for reopenAfterCommit). No existing caller breaks. Could collide only if another TU defines rec::openScan.
evidence: read diff. Not built, so link behaviour is plausible, not run.

severity: minor
where: scope of the change set (core/rec_store/PackStore.{h,cpp}, test/rec_ram_file.h, test/native_tests.manifest, test_rec_store_wedge.cpp) vs the task title "AppProfile lent key lifetime"
scenario: The working tree mixes the lent-key fix (AppProfile.{h,cpp}, one test) with a much larger, unrelated PackStore change: new `mode` value 3 (kFailed), new `scanning` field (struct layout and size change), heap-sorted open, compactImpl/skip delete, Full-vs-Io mapping, reopenAfterCommit. Committing it as "lent key lifetime" mislabels the change. PackStore.h is a shared header, so a reviewer of the keyfix would not expect the contract surface (FileOps, mode semantics, struct layout) to move. No caller reads `mode` or `scanning` outside PackStore.cpp (grep of lib/ sim/ core/link_proto/ test/ for ".mode"/"kBlocked" found none beyond core/rec_store), so no break. The storage lens should judge the behaviour.
evidence: git diff HEAD --stat; grep over callers. Verified.

## Not covered (other lenses)
Heap-sort correctness, power-cut behaviour of del via compactImpl(skip), reopenAfterCommit memset of PackStore (it keeps f, idx, cache, buf and sizes; scratch is re-zeroed): storage lens. ISR/races: unchanged (no ISR code touched).
