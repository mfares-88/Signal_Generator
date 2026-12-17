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
