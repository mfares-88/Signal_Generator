# Track L progress (firmware-core), worktree c20-L, plan rev 4

## L2 record store - DONE (committed)
- core/rec_store/PackStore.{h,cpp}: pack v1, FileOps, sorted index, optional RowCache (open(..., cache, cache_cap)), name(), errName(). Err is uint8_t; Row, Stats defined.
- tests: test_rec_store, _io, _powercut, _fill; test/rec_ram_file.h; manifest +4 lines.
- Rows: T.1 io_cases=21 io_index_leaks=0 io_size_restored=1 compact_nospace=Io powercut_cases=2734 third_state=0 header_cut_cases=16 header_bad_with_data=damaged header_bad_no_data=Damaged header_newer_version=Version compact_cut_cases=21; T.2 fill_records=1000 fill_bytes=48016 reopen_equal=1 overflow_code=Full fill_large_records=197 idx_overflow=readonly idx_overflow_compact=Full list_file_reads=0.
- Loop C: 62/63. The one failure is test_core_purity: P2 "unknown directory" for core/rec_store, because test/check_core_purity.py ALLOWED_DIRS lists five directories and is not in any Track L gate's file list. With ALLOWED_DIRS extended in a scratch copy (not committed) the purity scan is 50 files, 0 violations (P10 frame limit included). NEEDS an orchestrator/architect change before L3 (four new dirs: rec_store, link_proto, link_ws, app_profile).
- Known approximation: stats.dropped counts record entries that did not fit; exact unless a dropped key is later replaced or deleted in the same pack.

## L2 fix-up (orchestrator ruling)
- test/check_core_purity.py ALLOWED_DIRS gains rec_store, link_proto, link_ws, app_profile (nothing else changed; deviation). Loop C: 63/63, every summary line build=0 run=0, test_core_purity "50 files, 0 violation(s)".
- Scratch/large files: /home/mfares/.cache/sg-c20/L/ (not /tmp). Do not wait with pgrep -f "run_pipeline.sh --logic" (matches the waiting shell itself); poll .pipeline/logic/summary.txt instead.
## Next: L3 (core/link_proto, link_ws, app_profile, tests test_link_base64/ws/session, test_app_profile), then L4.

## L3 link core - in progress
- Done and green locally: test_link_base64 (2603 checks), test_link_ws (14867), test_app_profile (162), test_link_session (26239; fixture replay 266 rows, 391 runs over tcp and ws, 68 board rows skipped as hardware-only, 0 failing). Core purity scan 62 files, 0 violations.
- Files: core/link_proto/{Base64,Line,Session}, core/link_ws/{Sha1,Ws}, core/app_profile/AppProfile; tests test_link_{base64,ws,session}, test_app_profile; manifest +4.
- Deviations: link::Caps gains player_table, player_slots_360, store_write_running, verbs (trailing); link::Buffers gains line, line_cap (onLine copies the frame and terminates it, never writes to its argument); app_profile::Player gains running and slots_per_360 (reporting and the PLAYER_LIMIT check only; the raster is G1b/FW3); onOverflow() added to link_proto for the TCP line rule; a member name containing a JSON escape matches no member; more than 16 members of a frame: the first 16 are kept.
- Next: X.1 (xtensa), mutations M7/M8/M9/M14/M24/M25/M34, loop C, commit.

## L4 sim/device - DONE (committed on claude/c20-L)
- sim/device: CMakeLists, build.sh, main.cpp (sockets, control, coverage), device.{h,cpp} (store on stdio, app_profile, Executor with simulated engine, protocol-1 via dispatchJson), sysio.{h,cpp} (OS calls; `<unistd.h>`/`<signal.h>` declare a global `link()` that clashes with `namespace link`), run_fixtures.mjs (--bin / --host), lib/, tools/{board_fill,board_clean,board_powercut}.mjs + serial_reset.py, tests/selftest.mjs (50 checks, runner negative controls).
- Rows: S.1 any_addr=0 loopback_binds=2 wire_control_verb=0; S.2 ws=ok tcp=ok proto_ws=195/195 proto_tcp=196/196; S.3 101/101/101/403/403/403/404. Loop C 67/67.
- DEVIATION to rule on: S.2 expects n = rows_ws (263) but acceptance.sh counts the 68 board rows in rows_ws; the simulator runner skips them (task order), so n/n is 195/195 and 196/196 (= rows_ws - rows_board_ws).
- Board tools are hardware-deferred; powercut --sim only tests the tool (SIGKILL, not flash). --erase-pack empties the library over the link (no wire verb for deleting the pack file). board_stop_latency.mjs (B-FW.15) not written (not in the L4 list).

## L5 Studio link - DONE (committed on claude/c20-L)
- Files: studio/src/link.js (Link: idle|connecting|proto1|ready|lost, id request/reply, 3 s timeout, no retry, BAD_* ack without id fails all pending), studio/src/device.js (DEVICE panel, all dev-* ids of 6.8; extra ids dev-more, dev-count, dev-note, dev-apply-stored, dev-compare-out, dev-overlay, dev-restore-file), main.js (initDevice, documentChanged hook), index.html, style.css, package.json (description), playwright.config.mjs (projects editor, link, link-board), tests/sim_device.mjs (helper: stdin control only, `test` with a `sim` fixture), tests/helpers.mjs (+link/board helpers), link_{connect,verbs,errors,lost}.spec.mjs, board_{link,store}.spec.mjs, tools/{min_link_tests,min_board_tests,link_shots}.txt.
- Suites: editor 86/86, link 51/51 against sim_device, link-board 13 skipped without STUDIO_DEVICE_URL (13/13 pass against a hand-started simulator as a self-check of the spec code only, not a board). Verbs 9/9 in coverage, 10 screenshots.
- Rows (now): B.5 spec_files=4 raw_socket_uses=0 helper_socket_uses=0; B.2/B.3 file keys min_link=51 shot_names=10 npm_deps=1; their summary keys need the L6 runner (summary.txt).
- Notes for L6: (1) run `--project=editor` and `--project=link` as separate invocations; Playwright empties the output dir at the start of each invocation, so run `link` last (shots are written to <output>/<name>.png). Plain `npx playwright test` now also runs link-board, which reports 13 skipped. (2) coverage dir = parent of the Playwright output dir + /coverage (`--output <dir>/playwright` gives <dir>/coverage); STUDIO_COVERAGE_DIR overrides. (3) compare uses a second WASM instance (no mutation of the document).
- Deviations: backup file format `{format:"siggen-backup",version:1,records:[{key,rec}]}` chosen by L5 (not in the plan); COMPARE result values match|phases|mismatch|none; core.js untouched (uses core.x.sg_save_record / sg_load_record).
