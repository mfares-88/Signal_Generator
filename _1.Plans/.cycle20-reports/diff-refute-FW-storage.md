# G-R2 diff refute, lens `storage` (c20-L..c20-FW)

Scope: lib/link_fw (pack_file_lfs, store_fw, player_table), lib/wifi_link, src, core/rec_store and core/app_profile as consumed.
Status: finalized at turn limit. Counts: critical 0, major 2, minor 3. Unchecked items listed at the end.

## Findings

### F1 (major) A delete is refused with STORE_FULL when the pack is full of live records
where:    core/rec_store/PackStore.cpp:258-266 (makeRoom), called from del() at :460
scenario: Fill the pack until put answers Full with no dead entries (end == live bytes). The tombstone of a
          long key (16 + pad4(klen), 80 B for a 63-byte key) no longer fits in the room left, and makeRoom
          compacts only when dead entries exist, so del() returns Full. When the room left is under 20 B, no
          delete fits at all: every delete, every new put and every replacement that grows a record answers
          STORE_FULL, and nothing on the board can free space (no compact verb, no format verb). The user
          cannot delete the profiles that fill the store.
evidence: ran a scratch test (RamFile, Store(1000, 262144)): 197 largest records, then small records of
          decreasing size until Full: records=208 end=262116 remaining=28; `delete big key -> Full`, while
          `delete small key -> Ok`. Remaining < 20 B (complete wedge) was not constructed, only derived from the
          same code path.

### F2 (major) The boot room check counts the pack and a leftover compaction temporary as used, so a store can switch itself off
where:    lib/link_fw/store_fw.cpp:storeFwBegin, `total - used < kMinFsFree` check, which runs before probe() and
          rec::open() (open is the only code that removes /lib/profiles.tmp)
scenario: (a) Power cut in compaction after sync(1) and before the rename finishes: /lib/profiles.tmp stays with
          up to about 262 KB of live data. At the next boot used = pack + tmp + metadata, which can exceed
          1,048,576 - 589,824 = 458,752, so the result is `[store] off: no space`. The temporary is never
          removed because rec::open does not run, so the store stays off at every boot and every profile
          command answers Unsupported. The data is on flash but cannot be reached from the board.
          (b) With no fault: a pack near 262,144 B plus a DSL library of more than about 190 KB on the shared
          partition also gives `off: no space` at the next boot, which locks the stored profiles away.
evidence: read storeFwBegin order and PackStore open (:317-319). The figures are arithmetic from the partition
          (spiffs 0x100000) and D-L23. LittleFS block and metadata overhead were not measured on the board.
          Scenario (a) has a narrow window (after sync(1), during close and rename), which is plausible but not reproduced.

### F3 (minor) A full file system answers STORE_IO, not STORE_FULL, below the store quota
where:    core/rec_store/PackStore.cpp:233-246 (writeEntry), :528-543 (compact); lib/link_fw/pack_file_lfs.cpp appendAt
scenario: The partition is shared with the DSL files, and the 589,824 B room is checked only at boot. A DSL save
          after boot can fill LittleFS. The next profile.put then fails its append (ENOSPC), or the compaction
          temporary does not fit, and the client gets STORE_IO, an I/O fault, although the cause is lack of space.
          The store itself is left intact (I19 holds: truncate back to end).
evidence: code read; the ENOSPC errno is never inspected (append returns bool). Not run.

### F4 (minor) A failed reopen after a successful rename leaves the RAM index describing the old file
where:    lib/link_fw/pack_file_lfs.cpp commitTemp (rename ok, ensureOpen(0) false -> returns false) and
          PackStore.cpp:539-543 (compact treats false as "not committed")
scenario: The rename replaced the pack, but the reopen fails (for example, no file descriptor or memory).
          compact() returns Io and keeps the old offsets and end. Until the next reboot, every write answers Io
          (size < end) and every get reads old offsets in the new file, which fails the record CRC (Io). list
          and name still show rows from the cache. No data is lost; a reboot rebuilds the index from the
          compacted file.
evidence: code read; not run.

### F5 (minor) The boot open of 1,000 unsorted records shifts the PSRAM row cache O(n^2)
where:    core/rec_store/PackStore.cpp:130-137 (insertSlot with a 140 B RowCache), called for each new key at open
scenario: Keys appended in descending order since the last compaction: each insert shifts every row, which is
          about 1000^2/2 x 152 B = 76 MB of PSRAM moves at boot, plus 2 preads and one decodeProfile per entry.
          This could exceed the B-FW.6 limit open_ms <= 3,000. After a compaction the file is sorted and no shift happens.
evidence: arithmetic only; plausible; open_ms measurement is hardware-deferred (B-FW.6).

## Checked, no defect found
- Rename over an existing file: littlefs 2.11 lfs_rename_ (lfs.c:3969-4070, esp_littlefs 1.23.4 source in
  ~/.cache/sg-c21 idf-component-cache; the build uses 1.23.1 prebuilt, same littlefs major/minor 2.11) does the
  DELETE of the old target, the CREATE, the FROM_MOVE and the DELETE of the source in one lfs_dir_commit when
  both are in one directory pair. Across pairs, gstate move covers it. Both files are in /lib, so the
  replacement is atomic.
- Power cut in put or delete: a littlefs append is not visible until fsync, and a torn tail is truncated at open (rule 4).
  A leftover temp is removed at open (but see F2).
- CRC and length checks at load: readEntry checks sync, kind, key_len, rec_len bounds, total <= file, CRC and an
  increasing seq. get re-checks the record CRC. compaction re-checks sync and CRC before copying.
- D-L22: doPut and doDelete check running() (exec->running, bound whenever exec exists, with or without the
  player). Compaction is reachable only through put and delete (makeRoom); no other caller is on the board.
  The check and the write run in the same manager task, so a Start cannot fall between them. The boot probe and
  rec::open run in setup() before execBoot starts the output.
- Boot pattern: execPlayTable -> applyPatternRef never calls storeKey or setPatternKey; the boot restore
  reads settings.pattern_key only. A played profile does not become the boot pattern.
- ISR during flash ops: onAlarm is IRAM (CONFIG_GPTIMER_ISR_HANDLER_IN_IRAM=1), but CONFIG_GPTIMER_ISR_IRAM_SAFE is
  not set in the prebuilt sdkconfig, so the alarm is held off while the cache is disabled. This is the
  known limit of D-L22 and D-L25. Store writes are refused while running; WiFi credential NVS commits
  (wifi_creds commitCreds) and the existing settings writes still happen while running. That falls within
  the plan's stated NVS-commit limit, so it is not a new finding.

## Not checked (turn limit)
- Migration from a previous on-flash format (no earlier pack exists; Version path read only).
- esp_littlefs vfs_littlefs_rename wrapper (open-file checks) and ftruncate on an open fd in 1.23.1 prebuilt.
- Whether LittleFS reads really go through esp_partition_read (A-R4-4; hardware B-FW.12b).
- Timing of compaction (B-FW.7), open_ms (B-FW.6): hardware-deferred.
