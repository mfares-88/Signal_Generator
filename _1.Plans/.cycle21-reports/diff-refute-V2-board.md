# diff-refute-V2-board (lens: board-independence + flash safety; scripts only)
Scope: git diff 90e02cc..9b4c028 -- idf/build_board.sh idf/flash_board.sh idf/tools/lv_conf_parity.sh;
git diff 9b4c028..0a7ec32 -- ports/board.h. Read-only; no builds. Counts: critical 0, major 0, minor 5.

## Verified (no finding)
- ports/board.h 9b4c028..0a7ec32: one comment line in uiRuntimeLock only (diff read). No code change.
- On-disk images of all three idf/build dirs: sha256 of bootloader/partition-table/siggen.bin equals the
  build_board.images record (run by hand: sha256sum vs file); IMAGES line 1 equals the last IDFBUILD line.
- FIRST_ERASE "0x9000:0x5000 0x810000:0x400000" is compared by exact string to the table-derived
  "0x%x:0x%x" form; mismatch or missing nvs/spiffs label stops before any erase (read). Erase runs only
  after all checks and only with --first (read).
- Backup .sha256 in captures/p4-backup: one line, names exactly p4-factory-demo-full-32MB.bin
  (cat -A + the script's sed: names-ok). Extra/garbage lines are not stripped, so they refuse (read).
- lv_conf_parity.sh on scratch copies of compile_commands.json (scratchpad, not the repo build dir):
  waveshare_p4_10in and -bench: "LVPARITY diff=0 allowed=5 compared=284", rc=0. Mutation: LV_CONF_PATH
  pointed at boards/other -> p4-preprocess-failed rc=1 (fails closed).
- Real build log (idf/build/waveshare_p4_10in/build_board.log): the 4 shared warnings appear as
  absolute REPO paths, so the regex matches; the allowlist (4 entries) acts as a canary: a prefix
  mismatch gives shared_warnings=0 -> "stale-entry-remove-it" FAIL, not a silent pass.
- Cleaned components (sg_core sg_app sg_platform main <board>) equal the repo-owned components
  (idf/main, idf/components/sg_app, sg_core, platform/esp/sg_platform, boards/<board>).
- Image-record failure path: write_images failing turns PASS into FAIL; IMAGES removed at run start, so
  a killed/failed run leaves no IMAGES and a truncated LOG: flash refuses.

## Findings

### F1 minor - images are tied to the PASS line but not to the source revision
where: idf/flash_board.sh (step 3), idf/build_board.sh write_images
scenario: build PASS at one commit, then edit or check out other sources and do not rebuild; flash_board
  accepts (log PASS, hashes match) and flashes the old image. Evidence: grep for git/-nt/mtime in
  flash_board.sh returns nothing; the three build dirs were built 2026-12-17 23:20-23:22 while ports/board.h
  changed later (0a7ec32) and the images were not rebuilt (harmless there: comment only). The
  app_sha256 printed after the flash is the only cue for the user.
evidence: read + grep + file mtimes. Verified.

### F2 minor - check-to-write window and unchecked write_flash_args
where: idf/flash_board.sh lines ~79-93 (hash), ~141-160 (backup sha256 of 32 MB, chip-id esptool), 7 (write)
scenario: (a) the hash is taken in the python block; the three files are read again by esptool seconds
  later (after the 32 MB backup hash and the chip-id call). A build running in that window (see F3)
  changes what is written; the final "app_sha256=" is recomputed from disk after the write, not compared
  with the verified hash, so it can print a hash that was not the one checked. (b) flasher_args.json is not
  hashed and its write_flash_args (--flash-mode/--flash-size/--flash-freq) are passed to esptool
  unchecked against the board (flash.conf has no flash-size field); a reconfigure that rewrites
  flasher_args.json without relinking would pass the image checks. esptool patches the image header with
  those values. Plausible, not reproduced (needs a concurrent build or a hand-edited json).

### F3 minor - no lock on idf/build/<board>; concurrent runs
where: idf/build_board.sh (LOG truncate, rm IMAGES, rm sdkconfig/obj, shared .build_start)
scenario: two runs on one worktree/board (A then B started during A). B truncates the LOG and removes
  IMAGES; A then appends its PASS line and writes IMAGES; B relinks siggen.bin later. Sequence A.PASS,
  B.fail (e.g. new warning): LOG last line = A's PASS, IMAGES = A's, disk siggen.bin = B's -> flash
  refuses (hash mismatch), good. But A's pipeline loop D reports PASS with sizes of an image that B has
  since overwritten; and B's touch of .build_start can make A fail "stale-image" spuriously. No silent
  wrong flash through the gate except via F2(a). APP_REPRODUCIBLE_BUILD is false (sdkconfig.json:20), so
  two builds of the same source differ in bytes and the hash does detect the swap. Plausible, not run.
  CLAUDE.md agent rule 2 (one build slot) is the only guard.

### F4 minor - warning counter blind spots (latent)
where: idf/build_board.sh count_warnings regex (line ~125)
scenario: only "<REPO>/file:line:col: warning: ... [-Wflag]" lines are counted. Not counted: linker
  warnings (ld: warning ...), CMake "Warning" blocks, Kconfig/sdkconfig "warning:" lines, component-manager
  WARNING lines, a compiler warning without a [-W...] tail or without a column, and any repo warning printed
  with a relative or symlink-resolved path. Today the log has none of these (grep -i warn of the two build
  logs shows only the 4 lib/ lines + the IDFBUILD line) and GCC under ESP-IDF prints absolute paths, so
  warnings=0 / shared_warnings=4 is currently correct. The path-mismatch case is caught only while the
  allowlist is non-empty (the 4 entries are the canary); if those 4 are fixed and the list is emptied, a
  prefix mismatch would pass as 0. Evidence: read of the regex + real log. Header comment says "compiler
  warning" so the linker gap is documented scope, not a defect against R21-2.

### F5 minor - generic script hard-codes board layout facts
where: idf/flash_board.sh (table check), idf/tools/lv_conf_parity.sh EXPECTED
scenario: the FIRST_ERASE check requires exactly two ranges and the labels "nvs" and "spiffs" for every
  board; a board whose table names the file system "storage"/"littlefs" or has one erase range cannot pass
  (fails closed, so a nuisance for a second ESP-IDF board, not a safety fault). EXPECTED hard-codes
  LV_CONF_PATH = boards/<dir-name>/lv_conf_board.h and the board name is derived from the build dir name
  minus -bench/-fault. Nothing leaks into core/ or UI; this is script-level only. Verified by read.

## Not checked
- flash_board.sh with a real port or esptool (hardware-deferred); the 32 MB backup .bin is not in this
  worktree (only the .sha256), so a full --check-only run would stop at step 4 here.
- build_board.sh not run (no builds allowed).
