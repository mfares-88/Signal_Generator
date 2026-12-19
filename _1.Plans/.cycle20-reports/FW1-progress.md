# FW1 progress (platform-esp)
- Base: HEAD 27a9725 (c20-G1b). Private build copy: /home/mfares/.cache/sg-c20/fw1 (rsync of main, .pio kept).
- No flash, no serial port opened (board mid-bench on c20-W).
- Files: platformio.ini (build_src_filter only), lib/link_fw/pack_file_lfs.{h,cpp}, lib/link_fw/store_fw.{h,cpp},
  src/main.cpp, src/exec_ports_esp.{h,cpp}.
## Facts checked (vendored source)
- arduino-esp32 3.3.13 / IDF 5.5.6 prebuilt; esp_littlefs 1.23.1 (littlefs 2.11): libjoltwallet__littlefs.a registers
  vfs_littlefs_{pread,pwrite,fsync,ftruncate,truncate,rename,lseek,fstat,unlink,mkdir}; rename = lfs_rename.
- FS/src/vfs_api.cpp: File::flush() returns void (fflush+fsync unchecked); File has no truncate; stdio buffer 4096 B
  (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL 4096 -> internal heap). Hence POSIX calls on /littlefs/... instead.
- Base figures: c20-W/G1b image 1,671,920, ram 77,704 -> fw_room_ram 2,296, fw_room_image 62,336 before FW1.
## Done
(in progress)
- Code written: lib/link_fw/pack_file_lfs.{h,cpp} (POSIX VFS IPackFile, fileOpsOf, boot probe), lib/link_fw/store_fw.{h,cpp}
  (PSRAM buffers, room check, probe, rec::open with row cache, app_profile, ops always bound), exec_ports_esp::profileOps,
  main.cpp (profileOps in gPorts, storeFwBegin before the manager task, manager stack 12,288), platformio.ini one line.
- Loop D (build 1): PASS image=1,689,184 ram=77,720 warnings=0. SIZE: ram_delta=3112 fw_room_ram=2280 image_delta=53232
  image_pct_x10=548 fw_room_image=45072. K.4 core_syms=84, K.6 1/1/2/0, K.1 0, K.2 0, W.1 pw_log_statements=0
  later_files_scanned=3. ISR.1 0, ISR.2 0, ISR.3 onAlarm 403754d0 0x7a, ISR.4 .iram0.text 83071; onAlarm bytes sha256
  equal to the G1b and G-M1 ELFs.
- PSRAM at store open (xtensa sizeof): Ctx ~6.8 KB + index 12,000 + row cache 140,000 + events 65,536 = ~224.4 KB.
- Loop C: running.
- Loop C: PASS 67/67. Build copy identical to main for all FW1 files. FW1 complete (not committed, not flashed).
