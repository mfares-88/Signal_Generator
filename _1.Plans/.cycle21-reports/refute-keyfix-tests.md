# refute-keyfix-tests (lens: test adequacy)

Scope read: git diff HEAD of test/test_app_profile.cpp, test/rec_ram_file.h, test/native_tests.manifest; untracked
test/test_rec_store_wedge.cpp; core/app_profile/AppProfile.*, core/rec_store/PackStore.* (reference). No builds run
(per task). All "fails pre-fix" claims are reasoning from the HEAD code.

Scope note: the working-tree diff is two unrelated fixes. (1) AppProfile lent key (AppProfile.cpp/.h, test_app_profile.cpp).
(2) A PackStore storage rework (240 lines: delete-on-full via compactImpl(skip), noSpace->Full, reopenAfterCommit/kFailed,
heap-sorted open), which is the cycle-20 FW-storage F1/F3/F4/F5 work, with test_rec_store_wedge.cpp, rec_ram_file.h changes and
the manifest line. Both are carried under the "keyfix" label in HANDOFF.md.

## Lent-key test (testLentKeyOutlivesWork): ADEQUATE
Fails pre-fix: HEAD playWork passes `st->work.key` as PlayTable::key. FakePlayer keeps the PlayTable by value
(`f->last = t`), so `last.key` aliases st.work.key. `r.put(b)` runs decodeInto -> st.work (doPut) before the store put, so
work.key becomes "beta" and `strcmp(lent,"alpha")==0` fails at the first check after put. Post-fix lent points to
lent_key[idle] and survives.
Mutation reasoning: a single shared lent buffer is caught by the refused-apply check (the key is copied before playTable
refuses, so "alpha" would be overwritten with "beta"). Writing into the live slot instead of idle is caught by the same check.
Assertions are real (pointer content, not just return codes). No existing test weakened or removed (diff for
test_app_profile.cpp is add-only: one function and its call in main).

### minor K-1: the test never calls apply a third time, and phase-set is not covered
where: test/test_app_profile.cpp:530-550
scenario: a regression that writes the next key into the slot that is still live after TWO accepted applies (for example
idle not flipping on acceptance) is not detected: the test stops after the second accepted apply and only checks lent2 against
a later put. doPhase (also through playWork) has no lent-key check.
evidence: read the test; `idle` flip is only exercised by the existing table-pointer test (ptrs), not for the key.

### minor K-2: only the fake player is tested
where: test/test_app_profile.cpp:57-65
scenario: the contract that matters (Executor stores `x.active.key = t.key`, Executor.cpp:641) is not exercised end to end;
the fake models it by keeping the pointer. Faithful to the contract, but a change in Executor's use of the key would not fail here.
evidence: read Executor.cpp:641; lib/link_fw/player_table.cpp:38-45 copies the key, so the board's real player is
not affected either way (the Executor is the holder).

## Wedge test (test_rec_store_wedge.cpp) and double

### major W-1: F3 (full file system answers Full) is proven only against a hook no real adapter binds
where: core/rec_store/PackStore.h:30 (`noSpace`, default nullptr); test/rec_ram_file.h:132; test/test_rec_store_wedge.cpp:testFullFileSystemAnswersFull
scenario: on the board (lib/link_fw/pack_file_lfs.cpp) and the host simulator (sim/device/device.cpp) FileOps.noSpace stays
null, so ioOrFull always returns Io; a full LittleFS still answers Io, exactly as before the fix. The test passes because the
double sets `report_space = true`. The third sub-case in the test ("without the hook the same failure stays Io") codifies the
behaviour the real adapters have today.
evidence: grep -rn noSpace over the repo outside managed_components/.pio: matches only PackStore.h, PackStore.cpp, rec_ram_file.h
and the new test. pack_file_lfs.cpp and device.cpp (the only other commitTemp implementers) have no noSpace binding.
Hardware/host behaviour for F3 is therefore unverified by any test.

### minor W-2: the double reports no-space only for append, not sync
where: test/rec_ram_file.h:79-82; PackStore.h:28-29 comment ("failed append or sync")
scenario: the header contract says sync failure for lack of space also maps to Full. The double sets last_no_space only in
append and clears it at each append, so a sync-time ENOSPC (LittleFS can fail at sync/close) is never simulated; also
compactImpl computes `why` before the sync, so a sync no-space failure yields Io. Untested and arguably wrong versus the comment.
evidence: read compactImpl (PackStore.cpp: `Err why = ...` before `ok = ok && sync`) and the double.

### minor W-3: F5 test (testOpenOfUnsortedKeys) has no assertion that can fail on pre-fix behaviour
where: test/test_rec_store_wedge.cpp:testOpenOfUnsortedKeys
scenario: HEAD open() also produced the correct sorted index (O(n^2) insertion shifts). The test checks only equality of
dump() before/after, which pre-fix code passes; the time is printed (open_desc_1000_ms) and never compared with a bound. On the
host the old path at n=1000 is also fast. So the test guards the new sort's correctness (useful: duplicates, tombstone
swap-removal, cache swap) but not the F5 regression. Pre-fix it fails only because rec_ram_file.h no longer compiles.
evidence: read HEAD lowerBound/insertSlot path (git show HEAD:core/rec_store/PackStore.cpp) versus the test.

### minor W-4: "fails pre-fix" for the whole wedge file and ALL rec tests is a compile failure, not a behaviour failure
where: test/rec_ram_file.h:132 (`o.noSpace`), included by every rec-store test
scenario: with HEAD PackStore.h, FileOps has no noSpace member, so every test including rec_ram_file.h (test_rec_store*,
test_app_profile) stops compiling. Coupling the shared double to the new field is acceptable, but a per-case failure proof
for F1/F4 cannot be read off the pre-fix build; by reasoning F1 (HEAD del -> makeRoom -> Full on a pack with no dead
space, and with <20 bytes left) and F4 (HEAD compact returns Io with stale offsets after a renamed commit) would fail behaviourally.
evidence: reasoning only; not run.

### Checked OK
- F1 cases (testDeleteOnAFullPack, ...UnderTwentyBytesLeft) assert Ok, NotFound afterwards, record counts, later put, and a
  reopen. HEAD's del needed entryBytes(klen,0) of room (80 B for a 63-byte key) and compaction cannot reclaim on an all-live pack, so
  these fail pre-fix. testDeleteStillAppendsATombstoneWhenItFits guards the unchanged path.
- F4 cases (commit_then_fail; die_after_commit) assert index/file agreement, the Io-until-reopen state and a clean reboot; the double's
  commitTemp really renames before failing, which is the stated hazard.
- No existing rec_store test file is modified (git diff --stat empty for test_rec_store*.cpp); the double's changes are additive and reset
  in resetCounters (die_after_commit/commit_then_fail yes; report_space and last_no_space not reset, harmless).
- Manifest entry: same flags/sources as the sibling rec_store entries (PackStore, Profile, Crc32, Record); 68 manifest rows with the new
  one, matching the "68/68" in HANDOFF.md. Not re-run.

## Commands run
- git diff HEAD / grep / read only. No build, no test run. Loop C result "68/68 PASS in the keyfix copy" is from HANDOFF.md, not re-verified.
