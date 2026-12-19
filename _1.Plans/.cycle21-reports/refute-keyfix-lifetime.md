# Refute: AppProfile lent key + PackStore (lens: memory safety, lifetime, ownership)

Scope: working tree vs HEAD b1a35b5; core/app_profile/AppProfile.{cpp,h}, core/rec_store/PackStore.{cpp,h}.
Read-only. No build, no edit. The only command that compiled anything was one `g++ -fsyntax-only` of a 3-line
snippet fed on stdin (nothing written to the repo).
No earlier report names "lent key"/"keyfix"; the finding it addresses is FW3-progress.md:19 and
diff-refute-FW-races.md:43 (key lifetime, Executor.h:280).
Note: the PackStore diff is much larger than a lent-key fix (heap-sort open, kFailed mode, delete-by-compaction,
noSpace). I reviewed all of it under this lens.

## Verdict on the lent key (AppProfile)
Sound. `lent_key[idle]` is written only while slot `idle^1` is the live one; `idle` flips only after playTable
returned None (AppProfile.cpp:113-118). A refused apply overwrites only the non-live slot; the engine rollback
(Executor.cpp:158) re-applies x.active, whose key/table are the live slots. decodeProfile memsets Profile, so
`work.key` is NUL-terminated within 64 bytes (Record.cpp:149,171). `init` memsets State, so the first slot is 0.
The fix is redundant for the firmware player (lib/link_fw/player_table.cpp:34-49 already copies into its own
two-slot buffer) but not wrong; it closes the contract for any other player.

## Findings

### F1 major (outside the lens: build break, verified)
where:    core/rec_store/PackStore.h:30 (default member initializer on FileOps::noSpace); sim/device/device.cpp:149 and :241
scenario: FileOps now has a default member initializer, so PackStore is a non-trivial type. sim/device/device.cpp
          calls `memset(&ps_, 0, sizeof ps_)` on a rec::PackStore at both lines. sim/device/CMakeLists.txt:31 builds
          with -Wall -Wextra -Werror, so -Wclass-memaccess turns into an error and sim_device (loop B) does not compile.
          PackStore.cpp itself already works around this with static_cast<void*> (lines 340, 516); the sim was not updated.
evidence: `g++ 15.2 -std=gnu++17 -Wall -Wextra -Werror -fsyntax-only` on `memset(p,0,sizeof *p)` with p a
          rec::PackStore*: "error: clearing an object of non-trivial type 'struct rec::PackStore' ... [-Werror=class-memaccess]".
          The sim files were read, not built. At HEAD FileOps had no initializer, so this is new in the diff.

### F2 minor (verified by reading; the end=0 part predates the diff)
where:    core/rec_store/PackStore.cpp:454 (scanning = 1) with the early returns at :460, :466, :471, and :479
scenario: a file read fails mid-scan (applyEntry or readEntry returns Io), or sortIndex fails. openScan returns Io
          with `scanning` still 1 (or the index half-sorted), `end` = 0, mode = 0, count > 0. open() has no caller-side
          reset. sim Device::openStore keeps the store after a non-Ok open (open_err_ is only stored, device.cpp:242-244).
          A later put then runs lowerBound on an unsorted index; del's removeSlot takes the swap-with-last branch
          (:192) and breaks key order permanently; writeEntry sees sz > end(0) and truncates the pack to 0 (that
          truncation existed before the diff). The new flag makes the inconsistency persistent. Firmware is not
          affected: store_fw.cpp:136 turns the store off on any non-Ok open.
          reopenAfterCommit sets kFailed on the same path, so the in-store use is gated; only the public open() is exposed.
evidence: read PackStore.cpp 451-480 and store_fw.cpp:133-136; sim/device/device.cpp:241-244. Not run.

### F3 minor (plausible, not verified)
where:    core/rec_store/PackStore.cpp:381-382 (`why = ioOrFull(s)` when `!ok` after the read/CRC step) and :301-303
scenario: compactImpl's `ok` is false because the source readAt failed or the entry CRC mismatched, not because an
          append failed. ioOrFull then asks FileOps::noSpace, whose contract is "the last failed append or sync". An
          adapter that does not clear its flag per operation would answer Full for a read error. The test RamFile
          clears it on each append (rec_ram_file.h:79), and the firmware adapter does not bind noSpace (pack_file_lfs.cpp:136-150),
          so no current caller can hit it.
evidence: read only.

### F4 minor (verified by reading; behaviour, not memory)
where:    core/rec_store/PackStore.cpp:388 and :605-608
scenario: del on a store with no room for a tombstone calls compactImpl(slot). If commitTemp reports failure after
          the rename really happened, reopenAfterCommit rebuilds from the compacted file (the key is gone) and
          returns Io. The delete took effect but the caller sees failure, and the generation is recomputed. The
          comment says "the compaction is not confirmed", so this is documented, but a client retry gets NotFound.
evidence: read only.

## Checked and found sound (no finding)
- Heap sort: siftDown indices l,r < n; swapSlots moves idx and cache together; slotKey without cache reads
  key_len <= 63 bytes into have[64] and terminates; with cache the row is memset then key-copied (setCache), so
  strcmp is bounded. Keys are unique (findSlot dedups during the scan), so ordering is total.
- Scan mode: applyEntry replace/tombstone/insert keep idx and cache aligned; findSlot during a scan reads into stack
  buffers, never s->buf, so the entry being applied is not clobbered; overflow guard (count >= idx_cap) precedes
  every insert; removeSlot scan branch copies count-1 (self-copy when pos is last is harmless).
- compactImpl: source reads use index lengths (<= 63+1247) into s->buf (cap >= kMaxEntryBytes); skip slot removed
  only after commit succeeded, then offsets renumbered with cache; failure before commit leaves idx untouched and
  removes the temp.
- reopenAfterCommit: copies FileOps, buffers and caps by value before memset, restores them, rescans; every public
  entry point (put, del via writeGate; get; name; list; compact) checks kFailed. scanning may stay 1 after a failed
  rescan but mode kFailed gates all users.
- put: key copied to a local before makeRoom, slot and insert position re-found after a possible compaction/reopen.
- AppProfile.h State grows by 128 bytes; State is memset in init and placement-new'd at a fixed address in store_fw
  (Ctx in PSRAM), so the lent pointer into State stays valid. A State that is copied or moved after a playTable would
  leave the executor with a pointer into the old copy (plausible only; no such code found).

## Commands run
- grep/cat/sed reads of the four files, Executor.h/.cpp, player_table.cpp, store_fw.cpp, pack_file_lfs.cpp, sim/device/device.cpp.
- `g++ -std=gnu++17 -Wall -Wextra -Werror -fsyntax-only -Icore ...` snippet: fails with -Wclass-memaccess (F1).
- No test or pipeline run (read-only task). Hardware: nothing applicable; all hardware-deferred items untouched.
