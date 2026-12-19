# G9 refute: protocol-parity + storage + ownership-races (cycle 17, diff c18-base..c17-S1)

Read from `c17-S1` with `git show`; plan rev 3. Scratch build of the tree at c17-S1 (git archive) outside the repo.
No critical or major finding. Seven minor findings.

## Findings

```
severity: minor
where:    lib/storage/PatternStorage.cpp (listPatternsBounded, the `stopped && more` line)
scenario: /patterns holds exactly 16 .dsl files plus any later non-.dsl entry, e.g. a stray
          `<key>.tmp` from a power cut during saveDslSafe, or a `.bin` cache. The walk stops at the
          16th key and getNextFileName() returns the .tmp/.bin name, so more=1 and full=1. HOME shows
          "SAVED (more on device)" when nothing else is stored.
evidence: read; vendored vfs_api.cpp:494-512 getNextFileName returns any DT_REG entry and does not filter
          by extension. G4 reported this as a risk too. Not run on hardware.
```

```
severity: minor
where:    lib/storage/PatternStorage.cpp saveDslSafe; lib/app_exec/StoredDir.cpp keepActive
scenario: A power cut between LittleFS.open(tmp,"w") and the rename leaves `<key>.tmp`. Nothing removes it
          except a later save of the same key. These files fill flash and use up the 64-entry visit budget.
          When the budget stops the scan with count < 16 and more = 1, keepActive returns early
          (`l.count != kStoredMax`). The active stored name is then dropped from the list
          (active = -1) while its table plays, and the closed box falls back to `scratch_dsl`, the P7/D6
          defect. Reaching the budget needs many entries, so this case is contrived.
evidence: read StoredDir.cpp keepActive guard and listPatternsBounded visit counter; not run.
```

```
severity: minor (plausible)
where:    lib/storage/PatternStorage.cpp saveDslSafe, rename fallback
scenario: First rename(tmp, dsl) fails -> the .dsl is removed -> second rename fails -> the .tmp is removed.
          Both the old and the new source are lost. The plan accepts this path (5.7, A13).
          lfs_rename replaces an existing destination (lfs.h), so the path should only run
          after a file-system fault.
evidence: read; vfs_api.cpp:101-135 VFSImpl::rename passes to ::rename. The esp_littlefs VFS wrapper is a
          prebuilt library and was not read. Not run.
```

```
severity: minor
where:    lib/app_exec/StoredDir.cpp storedSave / storedRemove
scenario: The active stored name is `w`. A DELETE user/w or SAVE user/w fails (the hook returns false), and the old
          file and its table stay in place. The marker is cleared anyway, so the box shows `scratch_dsl`
          for a table that still comes from `w`. This matches the StoredDir.h wording, but the display
          is wrong in a reachable case.
evidence: read; sameName() clear runs regardless of `ok`.
```

```
severity: minor
where:    core/app_core/Executor.cpp loadStored ("No such pattern")
scenario: A stored source of 2,048 bytes or more is listed in SAVED. On a tap, PatternStorage::loadDsl
          returns false because the file did not fit (PatternStorage.cpp:138-142). The UI shows
          "No such pattern" for a file it has just listed. The serial LOAD path has the same cap.
evidence: read loadDsl (returns full = available()==0); kDslSourceCap = 2048.
```

```
severity: minor (plausible)
where:    src/main.cpp managerTask (storedSync after execCommand); src/exec_ports_esp.cpp sdPublish;
          lib/ui_lvgl/screens_base/screen_home.cpp resync (readSaved then readStored)
scenario: `wheel_a` is the active stored name, and the user taps `wheel_b`. publishActive publishes the
          SavedList and raises the saved flag before markStored republishes the StoredList. A UI resync
          that runs in that window reads the new SavedList and the old StoredList (active = wheel_a), so
          the box shows wheel_a. The same happens after a serial COMPILE until storedSync runs.
          The second ui_update_saved always follows, so the display corrects itself on the next
          UI tick. The two lists are read under separate locks.
evidence: read; not observed in a run.
```

```
severity: minor
where:    test/test_app_dispatch_diff.cpp testRandomU5 (new_core_ref_for_waits); plan U5.3 expected line
scenario: Streams where a pending payload wait overlaps an inserted run boundary use the new core
          (legacy_runs=true) as the reference instead of the frozen code. Their number is printed
          (146 plain, 123 brace) but no check or acceptance row bounds it. If a change increases it,
          the frozen-code share of the 200,000-stream oracle shrinks and nothing reports it.
evidence: ran the scratch build: `new_core_ref_for_waits=146` / `=123`; no CHECK on wait_straddles.
```

## U5 oracle (rt::Arrival.synth): judged sound, not circular for the U5 property
- The straddle condition `next <= q < hi` (from the shipped-mode sleeps) matches the cases where the frozen run counts
  the inserted bytes in waitBytes (Dispatch.cpp:243-249). Hiding synth bytes only from available() keeps the
  wait's timeline the same as the shipped stream. A successful 6- or 21-byte wait reads real bytes only,
  because a reported run starts after the payload. serialPoll's `while (available() > 0)` still drains the
  synth bytes, because the real terminator byte arrives at the same time.
- On the diverted streams both sides run the same dispatchText. The check is then "flushRun dispatch ==
  line dispatch", which is the U5 property. Verb behaviour is pinned to the frozen code by testRandomSerial (0 mismatches).
- Mutants (scratch, -O2): rule off at the any-byte site -> `u5 built mismatches=30393`; rule needs 3 chars ->
  5073; rule off at the CR/LF site -> 39727. All three fail at test_app_dispatch_diff.cpp:476. Baseline: all
  lines 0 mismatches.

## Checked, no defect
- LoadStored/LoadDsl text ownership: the name is freed on every path, including nullptr, no textAlloc, alloc failure, load failure,
  compile failure, refused and not adopted. The buffer is freed by loadDslBody or after a failed load. No double free.
- U16 mirror: one dslCompile wrap in ref16_manager.cpp, and the executor shows the text before textFree.
- readStored/setStored/tableSeq before and after begin(): s_stored starts in the storedInit state (dynamic init);
  begin() re-inits only when seq==0. The first setStored comes after begin() (main.cpp:209/214). The UI's own copy guards
  `active < count`.
- StoredDir is touched by setup() and then only by the manager task, after setup's notification. All storage writes and
  deletes go through storedSave/storedRemove (grep shows no direct saveDsl/deletePattern caller).
- Manager stack: storedSync has no large locals (the names live in the static StoredDir). The LittleFS rename and scan
  depth on the 8,192 B task stack is hardware-deferred (B-14a `stk` >= 4,000).
- f.size() after flush (fflush + fsync, then stat because _written) reports the committed length (vfs_api.cpp:395-427).
