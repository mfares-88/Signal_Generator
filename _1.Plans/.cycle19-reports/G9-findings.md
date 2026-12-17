# Cycle 19 G9 diff refutes (c19-base..c19-R3b) — orchestrator transcription
## Storage / spike safety (refuter a7f36)
F1 major FIXED e500822: S3 MAC in esptool logs + wifi_link.cpp:149 MAC-derived SoftAP password defeated redaction; also plaintext in _2.Outcomes/7.*:74 (redacted in tree; history unchanged). Follow-up: random per-board SoftAP password in NVS (BSSID broadcast reveals MAC anyway).
F2 major: spikes/flash_spike.sh:74-89 + verify_s3_regions.sh:128-132 — re-flashing a spike over a spike takes a spike-state "pre-spike" reference; no check that the backed-up app is the main firmware; no compare with s3-cycle-start-4MB.bin; restore would write back the spike.
F3 minor: flash_spike.sh:97 P4 guard stops only >= v3.0; image accepts REV_MIN_FULL 100..REV_MAX_FULL 199 (v1.0-v1.99).
F4 minor: acceptance.sh:56,261 P.2 greps spike sources only (no managed_components/IDF, misses esp_rom_spiflash_*/bootloader_flash_*); no ELF-symbol row (nm check done manually: clean).
F5 minor: verify_s3_regions.sh:132,147 prints restore for -4MB.bin without checking existence/sha256.
## Board independence (refuter acef5)
UI-1 major: acceptance.sh:47,50 RE_PXLIT/RE_PXLIT19 miss align x-literal with y=0, lv_obj_set_style_{border,outline,line,arc,shadow}_width / translate_*, lv_style_set_*(&s,N) (ui_widgets.cpp:57,64,78,92), lv_obj_set_ext_click_area. HOME arc 18 px style invisible to RD.home.
UI-2 major PLAUSIBLE: src/lv_pool_alloc.cpp:33-37 internal fallback (PSRAM init fails) -> ~73.5 KB internal after UI, same level as the F24 boot-loop image; silent except pool=internal.
UI-3 minor: screen_home.cpp:211-213,415-420 three LEDs hard-coded vs BoardCaps.signal_outputs (WAVE uses caps).
UI-4 minor: font_px caps at montserrat_28; Metrics font_value 40/48 ignored (fonts not enabled). Known since c17; defer to Phase 8a.
UI-5 minor: screen_wave.cpp:673-695 canvas cell < 12 px -> ch=0 -> false "PSRAM required" and pixelAlloc(0).
## Ownership / races (refuter a38bd)
R-1 major: screen_home.cpp:290-311 step_restore_from_owner (and ui_shell.cpp:68-77 send_rpm): refused submit restores to readState base_rpm from before queued SetRpm; queue (app_bus.cpp:29, 16 deep, xQueueSend timeout 0) drains later; Executor::setRpm (Executor.cpp:202-215) publishes p.ui.rpm only on clamp/refusal -> displayed RPM != owner RPM (I7). Sim test stepper_refused_owner_rpm uses fixed base_rpm with no queue.
R-2 minor PLAUSIBLE: ui_picker.cpp:212-218 + picker_refresh :365-372 — refresh during a held row press shifts rows under lv_table row_act (lv_table.c:579-603) -> different entry loaded on release. Fix: cancel pending press on refresh.
R-3 minor: screen_wave.cpp:94-104 with app_bus.cpp:157-163,316-320, Executor.cpp:107-108 — null active table published as valid=1 slot_count=0 -> WAVE keeps stale canvas/cursors. Fix: treat slot_count==0 as no table, clear/label canvas.
R-4 minor: screen_wave.cpp:491-505 strip press in the same pass as table seq change: tap lost by reset_cursors (consistent with D21; record only).
