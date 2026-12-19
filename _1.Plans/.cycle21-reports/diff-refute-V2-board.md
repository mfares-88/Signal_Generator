# Cycle 21 gate V, second pass - diff refute, lens board-independence + flash safety

Worktree /home/mfares/0.Projects/00.Signal_Generator-c21P4, HEAD 0a7ec32. Scope: plan 21 section 23.2.
Counts: critical 0, major 1, minor 6.

## Commands run (all read-only)
- git diff 90e02cc..9b4c028 (8 listed files); git diff 9b4c028..0a7ec32 -- ports/board.h (comment only)
- python3 on the count_warnings body of idf/build_board.sh with a synthetic 8-line log: result "3 0 ..." (see M1)
- bash idf/tools/lv_conf_parity.sh idf/build/<each of the 3 dirs>: LVPARITY diff=0 allowed=5 compared=284 x3.
  Side effect: the script writes its work files to idf/build/<dir>/lv_conf_parity (ignored build dir).
- Not run: builds, flash_board.sh (needs the attached P4 port; p4_port.sh runs before the chip-id-file path).

## Findings

### M1 major | idf/build_board.sh:99-151 (count_warnings) | a warning can pass as warnings=0
scenario: the regex needs `^$REPO/<path>:<line>:<col>: warning: ... [-Wflag]$`. Not counted: a GCC warning with a
relative path, a linker warning (`ld: warning: ...`), a flagless compiler warning (`cc1plus: warning: command-line
option ... valid for C/ObjC but not for C++`), a line without a column, kconfgen / CMake "Warning" lines (e.g. an
unknown or renamed option in sdkconfig.defaults.board). Any of these in new code gives warnings=0 and PASS, and
flash_board.sh then accepts the build.
evidence: ran the script's python body on a synthetic log with 8 warning lines; 3 counted (absolute path + flag
variants), 5 not (relative, ld, cc1plus, flagless, no column). The current logs have none of these classes
(grep 'warn' on idf/build/*/build_board.log: only the 4 allowed shared lines), so the hole is latent, not live.
Mitigation seen today: the allowlist is non-empty, so an absolute-path mismatch (e.g. a symlinked $REPO) makes the
shared count fall below it and FAIL (stale-entry); that protection disappears when the allowlist is emptied.
There is no cross-check that every `warning:` line of the log was matched by the regex.

### M2 minor | idf/build_board.sh:58-61,176-185, idf/flash_board.sh | two runs on one idf/build/<board>
scenario: no lock. Run B starts while run A builds: B truncates `$LOG` (`: > $LOG`), so A's compiler output before
that point is gone and A's count_warnings reads a log without its own new-code warnings -> warnings=0 PASS (only
shared-warning loss is caught, as stale-entry). B also overwrites `.build_start` and removes sdkconfig/siggen.bin
under A, so A's stale-image test and the image record (sha256 taken at A's PASS time) can cover a mix of two runs;
the flash-time re-hash cannot see that, it only proves "unchanged since the record". Two build_board.images writers
with equal PASS lines (same sizes) are indistinguishable at flash time.
evidence: read; not run. Policy ("one build slot") forbids the case; the code does not enforce it.

### M3 minor | idf/flash_board.sh:62-139 vs 188-191 | hash check and esptool read are not the same read
scenario: images are hashed in the python step, then the backup check, the port search and `esptool chip-id`
(seconds, a serial round trip) run, then write-flash re-reads the same paths. An `idf.py -B ... build` (or a second
build_board.sh) in that window replaces siggen.bin; the new, unrecorded image is flashed. The closing
`app_sha256=` is computed from the file after the write, so it also shows the new hash, not the checked one.
evidence: read.

### M4 minor | idf/flash_board.sh:136,190 | flasher_args.json is not covered by the record
scenario: `write_flash_args` (`--flash-mode dio --flash-size 32MB --flash-freq 80m` in the current file) comes from
flasher_args.json, which is neither hashed nor compared with flash.conf (flash.conf has no flash size/mode/freq).
`idf.py reconfigure`/`menuconfig` outside build_board.sh rewrites flasher_args.json without touching the three .bin
files: the hash gate passes and esptool patches a different flash size/frequency into the headers.
evidence: read; cat of flasher_args.json shows the arguments; no check on them exists.

### M5 minor | idf/flash_board.sh:142-148 | the backup gate checks a hash file, not a backup
scenario: any file named BACKUP_FILE with a matching .sha256 passes: a truncated or zero-length read-flash result
whose .sha256 was generated afterwards, or a backup of another board. No size check against the 32 MiB the name
and plan section 6.7 state; no tie to this chip (MAC). P4_BACKUP_DIR, SG_BUILD_ROOT and ESPTOOL are also taken from
the environment. The real backup in the main checkout is 33,554,432 B (ls), so the present case is fine.
evidence: read; ls of ../00.Signal_Generator/captures/p4-backup.

### M6 minor | boards/waveshare_p4_10in/display_waveshare_p4_10in.cpp:223-230 (new comment) | claim about the port's error paths is not exact
scenario: the comment says the port "frees every block it took on each of its error paths" so the drop on failure
is below B. In esp_lvgl_port_disp.c (idf/managed_components, lines 354-362 and 440-453) draw_buffs[0] is assigned
only after buf2 is allocated, so when buf2 fails, buf1 is never freed (the err: path frees draw_buffs[*]): the drop
is B + small, not < B. The 2 x B threshold still separates it from the 3 x B success drop, and disp is NULL on that
path, so behaviour is right; only the stated margin (B versus 2 x B) is wrong, and a concurrent free of ~B then
suffices to reach 2 x B on that path, not 2 x B.
evidence: read of the vendored source.

### M7 minor | tools/capture/README.md:16-17,43-45 and pico_capture.py:337 (CP1) | docs still describe two channels
scenario: block now takes `--channels` (A,B default unchanged, verified by parse_channels/setup_channels/write_csv
tests at test_edge_checks.py:296-348 and the parser default). README "block" section does not list `--channels`,
says .npz holds `A`, `B` and the CSV header is `Time,Channel A,Channel B`; with C,D the npz keys and CSV header
are C/D. The --timebase help ("two channels: tb 2 = 10 ns") is a measurement for two channels; a 3-4 channel
request at a fast timebase fails at GetTimebase2 through chk() (exit 2), not silently. No code defect found.
evidence: read; test fake driver is the only check of PS4000A_CHANNEL_C/D key names (hardware-deferred).

## Checked, no finding
- 9b4c028 flash_board.sh: image record parsing, offsets equality, FIRST_ERASE derived from the table (labels nvs,
  spiffs; lower-case hex; matches flash.conf 0x9000:0x5000 0x810000:0x400000 and partitions.csv), .sha256 name check
  (blank lines, `*` marker; multi-name refused). build_board.sh: images file removed before the build; write failure
  turns PASS into FAIL; a NOT-RUN exit leaves the last PASS record valid (images really are those).
- lv_conf_parity.sh: BD made absolute; empty P4 macros an error; EXPECTED table = ALLOWED; ran x3 diff=0.
- GPIO_IS_VALID_GPIO in IDF 6.0.2 (esp_hal_gpio/include/hal/gpio_types.h:21) range-checks before the shift
  (SOC_GPIO_PIN_COUNT 55), so pinMode/attachInterrupt/detachInterrupt do not shift by >= 64.
- compat.cpp Serial.printf: va_copy/va_end balanced on every path; [cut] only on malloc failure.
- platform.cpp/.h: s_gpio_isr_ready written once on the main task after the core-0 job ended.
- Board independence: no GPIO literal outside boards/waveshare_p4_10in (p4_hw.c uses p4_pins.h macros;
  bench.cpp uses board::signalPins(), guards pin < 0 / capture_in >= 0); platform/esp and idf/main hold no board
  name. console_uart.h and board.h changes are comment-only. S3 image unaffected (board.h comment only).
- p4_port.sh: sysfs only, exactly one tty of 1a86:55d3, fails on 0 or 2+; every esptool call carries --chip, so a
  non-P4 CH343 board is refused by esptool.
- Bench image persists a rotation flip to NVS board/rot each boot: by design (D9, B-P4.8).

## Not checked
- flash_board.sh end to end (needs the attached board / fake sysfs); esptool v5 option spelling on hardware.
- Any behaviour needing the physical board (display, touch, flash write): hardware-deferred.
- Concurrency findings M2/M3 are from reading, not reproduced.
