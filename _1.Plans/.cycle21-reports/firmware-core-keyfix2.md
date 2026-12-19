# firmware-core keyfix2

## Files edited
- sim/device/device.cpp: ps_ reset by `rec::PackStore{}` (ctor and openStore) instead of memset; prof_ memset kept (State is trivial, not flagged); FileOps::noSpace bound (static per-device map, set from errno==ENOSPC in fappend/fsync_; no device.h change allowed).
- core/rec_store/PackStore.cpp: open() maps an Io from openScan to scanning=0, mode=kFailed (F2).
- test/rec_ram_file.h: RamFile::fail_read_at (reads fail from the n-th on; reset by resetCounters).
- test/test_rec_store_wedge.cpp: testOpenThatFailsMidScanLeavesTheStoreFailed.

## TDD evidence
- Item 1: before the fix `cmake --build` of sim/device failed with -Werror=class-memaccess at device.cpp:149 and :241; after, it builds clean.
- F2 test: red before fix (get/put/del not Io, pack truncated 280 -> 40: 4 failures); green after (1825 checks, 0 failures).
- Item 2 (sim noSpace): no test. ENOSPC cannot be induced portably in the sim; compile-checked only. Follow-up: bind noSpace in lib/link_fw/pack_file_lfs.cpp (platform-esp).
- Item 4 (F5 assertion): not possible. HEAD insertion-shift and new heap sort give identical file operations and identical results; the cost is CPU only, not observable through FileOps, and a wall-clock bound at n=1000 passes on both. The test guards sort correctness (duplicates, tombstones, cache) only. Nothing loosened.

## Pipeline
See below (appended after the run).
Commands (PATH includes ~/.platformio/penv/bin):
- `./tools/run_pipeline.sh --logic --studio --firmware` under `timeout 590`: killed at rc=124 during loop B (left a stale tools/serve.mjs on :8018, my own, killed afterwards). Loop C and D finished first:
  - LOOP C logic PASS tests=68/68
  - LOOP D firmware PASS board=esp32-s3-n4r8 image=1716000 limit=3080192 ram=79408 flash=1679129
- `./tools/run_pipeline.sh --studio` (separately, after killing the stale server): first attempt FAIL (port 8018 in use), second:
  - LOOP B studio PASS scope=editor+link link=PASS fixtures=648/648 tests=86/86 proto_ws=195/195 proto_tcp=196/196 link_tests=51/51 verbs=9/9 shots=10; webserial=hardware-deferred
- Loop A not requested.
Combined run was therefore not a single clean invocation; each loop passed in its own run.

## Follow-ups
- Bind FileOps::noSpace in lib/link_fw/pack_file_lfs.cpp (platform-esp).
- sim noSpace is compile-checked only (ENOSPC not inducible); uses a file-local map because device.h was out of scope (a member would be cleaner).
- F5 regression has no behavioural assertion (see above).
- Flash/timing: hardware-deferred.
