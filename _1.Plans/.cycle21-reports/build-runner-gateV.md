# build-runner gate V (cycle 21)

Target 0a7ec32 in clean copy ~/.cache/sg-c21/V2 (worktree --detach). Plan 21 section 23.3 rows.
Status: IN PROGRESS. Deviation: plan 23.3 names V=~/.cache/sg-c21/v-9b4c028 and base c21-base; this run uses V2 at 0a7ec32 per task.

## Progress (update as rows finish)

Setup: V2 = ~/.cache/sg-c21/V2 (worktree --detach 0a7ec32). B0 = ~/.cache/sg-c21/v-base (worktree --detach c21-base = 0e41deb).
c21-base resolves to 0e41deb (not 9b4c028). Logs: ~/.cache/sg-c21/logs/.

| Row | Result |
|---|---|
| S.1 | PASS: `git diff --name-only c21-base..0a7ec32 -- <S3 set>` = 0 lines |
| S.2 | PASS: ports/board.h only; code-line count 0 (comment-only) |
| D.7 | PASS: grep = 0 |
| D.7b | PASS: grep = 0 |
| D.9 | PASS: REQUIRES = 0; -Werror = 1 |
| D.3 | PASS: lock tracked 1; unpinned 0; managed_components tracked 0; lock holds the seven §6.2 pins (idf 6.0.2, lvgl 9.2.2, esp_lvgl_port 2.7.2, jd9365 2.0.2, touch 1.2.1, gt911 1.2.2, littlefs 1.23.4) |
| A.2 | PASS: 50 entries (keyboard 41, advanced 7, home 2) by field 2 (plan's "first field" wording is a field-2 count; the file's first field is target_min) |
| A.3 | PASS: grep = 1 |
| S.3 | PASS: baseline c21-base image=1689184 ram=77720 flash=1654129; V2 S3 image=1689184 ram=77720 flash=1654129 (equal). Logs ~/.cache/sg-c21/logs/S3-base.log, P1-V2.log |
| S.4 | PASS: nm count=1 (both ELFs); .iram0.text=83071 (both) |
| S.5 | PASS: (a) nm diff 0 lines; (b) objdump onAlarm diff 0 lines; (c) iram0.text sha256 equal. Mangled `_ZN17TableCkpGenerator7onAlarmEP9gptimer_tPK26gptimer_alarm_event_data_tPv` |
| P.1 | FAIL (expected limit line differs): actual `LOOP D firmware PASS exit=0 board=esp32-s3-n4r8,waveshare_p4_10in image=1689184,984320 limit=3080192,8388608 ram=77720,117130 flash=1654129,984320`; plan expects `limit=3080192,2097152`. Pipeline gates P4 at the 8,388,608 partition, not the 2,097,152 app ceiling of D.4/M2. Finding, not fixed |

## Continuation (second build-runner, 2026-12-19)

Background D.1 job from the first run (PID tree under build_board.sh) was waited for, not restarted.
| D.1 | PASS: normal `app_bytes=984320 app_partition_bytes=8388608 bootloader_bytes=23152 diram_used=117130 warnings=0 shared_warnings=4 idf=v6.0.2`; bench and fault both `app_bytes=989120 diram_used=117332 warnings=0 shared_warnings=4`. Log ~/.cache/sg-c21/logs/D1-idf.log, rc=0 |
| D.2 | PASS: all 17 lines of §8.2 D.2 with R21-3 console lines present once (grep -cxF = 1 each, incl. CONFIG_ESP_CONSOLE_UART_CUSTOM=y, NUM=0, TX=37, RX=38); `CONFIG_ESP_CONSOLE_UART_DEFAULT=y` = 0; BSS/XIP grep = 0. Also CONFIG_LITTLEFS_* present (12 lines) |
| D.3 | PASS (row 8, earlier) |
| D.4 | PASS: app_partition_bytes=8388608; app_bytes 984320 <= 2097152; bootloader 23152 <= 24576; diram_used 117130 <= 180000. Extra: P4 normal `.iram0.text`=73278 |
| D.5 | PASS: four lines, addresses 4ff02abe (onAlarm), 4ff02e0a (dedic_gpio_bundle_write), 4ff01ff2 (esp_timer_impl_get_time), 4ff02aac (micros); all begin 4ff. ELF idf/build/waveshare_p4_10in/siggen.elf |
| D.6 | PASS: grep -ciE = 0 |
| D.8 | PASS: normal, bench, fault each `COMPAT names=16 expected=16 unknown=0 includes=7 outside_sg_app=0 direct=0` |
| D.10 | PASS: normal, bench, fault each `LVPARITY diff=0 allowed=5 compared=284` |
| D.11 | PASS: `SRCSET s3=73 missing=9 expected=9 unexpected=0 extra_missing=0 stubs=-` (no awaiting B4 entry) |
