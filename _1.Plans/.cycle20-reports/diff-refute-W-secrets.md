# Diff refute: W1 + W2, lens "secrets, storage and security of the WiFi credentials"

Diff: `git diff c20-G1..d895a49` (worktree identical to d895a49 for `lib/wifi_link`, `src`, `lib/ui_lvgl`).
Spec: plan 20 rev 4, §6.10, §20.3, §21; rows W.1-W.4, W.11, W.12, SEC.1, RED.1.
This was a read-only review. No acceptance row and no build was run. The review was cut short on request; the checks not reached are listed at the end.

## Findings

### S-1 minor: typed passwords are left in freed LVGL pool blocks (verified from source)
- where: `lib/ui_lvgl/screens_base/screen_wifi.cpp:614-619` (SHOW/HIDE), `:144-152` (`wipe_entry`); LVGL `src/widgets/textarea/lv_textarea.c:532-535`, `:253`, `:303`, `:351`
- scenario: The user types a station password on JOIN (or a SoftAP password on SET PASSWORD) and taps SHOW. `lv_textarea_set_password_mode(ta, false)` copies `pwd_tmp` into the label and then calls `lv_free(ta->pwd_tmp)` without clearing it, so the whole password stays in a freed TLSF block of the LVGL pool. Every keystroke also calls `lv_realloc(ta->pwd_tmp, …)`. When the block moves, the old prefix is freed without being cleared. `wipe_entry` clears only the buffers that are live when it runs, so it cannot reach these copies. The password stays in the pool until the memory is reused. A core dump or a pool snapshot would expose it (risk K3).
- plan: §6.10 says "every copy the page made is secureZeroed". These copies are made by LVGL for the page.
- evidence: read `.pio/libdeps/esp32-s3-n4r8/lvgl/src/widgets/textarea/lv_textarea.c` and `lv_conf.h:43` (`LV_STDLIB_BUILTIN`). The QR code path is similar (`libs/qrcode/lv_qrcode.c:131,210`: `data_tmp` holds the payload and is freed without clearing). That buffer holds only the SoftAP password, which is shown on the LCD anyway.

### S-2 minor: `WifiCreds::save` never reports a failed write, so commitCreds can report a partial commit as "committed" (return value verified; power-cut case plausible)
- where: `lib/wifi_link/wifi_creds.cpp:41-51` (unchanged code that the diff now relies on), `lib/wifi_link/wifi_link.cpp:548-554`
- scenario: The board is in `Sta` on network A, and the user joins network B from the LCD with password Y. GotIp arrives and `commitCreds` calls `save(B, Y)`. If `putString("pass")` fails (NVS full), `save` still returns true. If power is cut between the `ssid` and `pass` writes, which are committed separately, the stored set is `ssid=B, pass=<A's password>, prov=true`. In the first case the serial line says `creds: committed`, `s_sta_ssid=B`, and the `nvs write failed` branch can never run. On the next boot the board joins B with A's password, goes to `Fallback` with `AuthFailed`, and has lost A's credentials. Before c20 the same pattern existed in provision, but rev 4 now claims that nothing unverified is stored (§21.6 B-N.8b).
- evidence: read the code. The ignored `putString`/`putBool` returns are verified. The power-cut window is plausible and was not exercised.

### S-3 minor: a partial inbound line is not wiped when the client goes away (verified)
- where: `lib/wifi_link/wifi_link.cpp:912` (`s_lineLen = 0` without a wipe), `:950` (`acceptClient`)
- scenario: A client sends `{"t":"provision","ssid":"X","pass":"secret…` and disconnects before `\n`, or a second client is accepted. `s_lineLen` is reset but `s_line[256]` still holds the password bytes. They stay until the next complete line or overflow clears the buffer, and a shorter next line overwrites only part of them. §6.10 item 1 requires the parsed `provision` password to be cleared. The completed-line path (`:926`) and the overflow path (`:934`) do clear it.
- evidence: read the code.

### S-4 minor: secrets kept in statics after the page closes or after a frame is sent (verified)
- where: `screen_wifi.cpp:43` (`static app::LinkState s_link`, not cleared in `close_wifi` `:522-537`); `wifi_link.cpp:588` (`name`, which holds `sta_ssid` in `emitLinkFrame`, is not cleared, although `esc` and `out` are)
- scenario: After the WIFI page closes, its static copy still holds `ap_pass` and `sta_ssid`. D-W19 calls the station SSID a secret. The AP password is allowed on the LCD and is also kept permanently in the bus's published `LinkState`, so the practical exposure is low. The plan's clearing rule covers passwords only, so this is recorded as minor.
- evidence: read the code.

### S-5 minor: an invalid stored `appw` is replaced silently, contrary to D-W5 (verified)
- where: `wifi_creds.cpp:74-85`, `wifi_link.cpp:1025-1033`
- scenario: NVS holds an `appw` that is present but invalid (under 8 characters, or not printable). D-W5 says the SoftAP is then not started and `last_err = Storage`. Instead, `loadApPass` returns false, a new password is generated and written over the stored value, and the only trace is the serial line `appw: generated`, which is the same line as on a first boot. This is a deviation from the plan text. It does not make the system less secure.
- evidence: read the code and compared it with D-W5.

## Checked and found clean (no finding)
1. **Entropy and ordering.** `esp_fill_random` has one call site, `makeApPass` (`wifi_link.cpp:501-508`). It runs after `WiFi.mode(m)` returns true, and `WiFi.mode` calls `espWiFiStart()` (`WiFiGeneric.cpp:602-700`). The vendored `esp_random.h:17-23,35-43` states that true random numbers need WiFi or Bluetooth enabled, and the code meets that condition. `WIFI_MODE_NULL` is refused. The entropy buffer is cleared.
2. **Bias and format.** The code uses `rnd[i] & 31` with 256/32 = 8, so there is no modulo bias. It produces 12 characters with a dash every 4, giving `xxxx-xxxx-xxxx` and 60 bits. The set `0123456789abcdefghjkmnpqrstvwxyz` matches D-W2 (`core/app_core/Net.cpp:71-79`).
3. **Storage.** The key is `wifi/appw`. It is generated once, at the first boot without the key, in any mode. `clear()` removes `ssid`, `pass` and `prov` one by one, and `appw` survives. **Migration:** the old firmware never stored an AP password, because it derived one from the MAC at each boot (`c20-G1:wifi_link.cpp` `startSoftAp`). No stored user-set value can exist, so the first c20 boot generates a password, as D-W4 intends. The rollback and NVS-erase cases are documented in §12.
4. **Serial output.** The only secret-related lines are `appw: loaded`, `appw: generated`, `appw: nvs write failed`, `SoftAP up … pass=<set>`, and `link: … sta=<set|none>`. The framework logs that would print an SSID (`STA.cpp:224 log_v`) are compiled out: the vendored sdkconfig has `CONFIG_ARDUHAL_LOG_DEFAULT_LEVEL 1` and `CONFIG_LOG_DEFAULT_LEVEL 1`, and `platformio.ini` sets no `CORE_DEBUG_LEVEL`.
5. **JSON escaping and buffer bounds.** The link frame passes both the SSID and `appw` through `jsonEscape`. Worst cases: an SSID of 32×6+1 = 193 fits in 198 bytes, and `appw` of 63×2+1 = 127 fits in 128. The frame is about 236 bytes worst case in AP mode and about 270 in STA mode, against a 384-byte buffer. On overflow `jsonEscape` returns "" instead of truncating. Bytes ≥ 0x80 pass through unchanged, so UTF-8 SSIDs are preserved. `scanRes` names are now escaped; the old code replaced quotes with spaces.
6. **Truncation.** In `provision`, a password over 63 characters is cut to 63 (`jsonGetStr` `:194`), but under try-then-commit a cut password fails to authenticate and is never stored. The LCD text areas are limited to 63 and 32 characters.
7. **Commit only on GotIp of the current `join_id`.**
   - `NetFsm.cpp:352-355` drops a stale or zero id. `gotIp` (`:180-190`) is the only step that returns `kActCommitCreds`, and only for `Lcd` or `Provision` joins.
   - `s_pend_*` can be written only by a holder of the busy flag (`takeRequests`, `handleProvision`).
   - Forget preempts and clears them through `releaseBusy`.
   - The return join uses only the stored credentials (`joinSaved`).
   - `provision` follows the same path.
8. **Bus and owner copies.** `takeLinkReport` clears the pending slot (`app_bus.cpp`). `NetExec` clears and frees the owned texts. The page clears its own `own_copy` buffers on every failure path and clears `pw` after submit.
9. **Protocol 1 (Android).**
   - The fields and order of the `link` frame are unchanged. `appw` is still sent in AP mode, and now also in `Fallback`, which is reported as `AP`.
   - `forgetWifi` still acks and then reboots.
   - The `provision` ack now means "accepted" (D-W22), and there is a new `busy` reply.
   - The Android automatic SoftAP join breaks because the password is now random. This is documented in D-W10, deferred to Phase 8b, and not new in this review.

## Not reached (review cut short)
- Running rows W.1, W.2, W.3, W.4, W.11, W.12, SEC.1 and RED.1. All are NOT-RUN.
- Whether a framework `first_connect` retry, or a leave-wait that ends by time, can deliver a GotIp from the previous association carrying the new tag. That belongs to the ownership-races lens. The commit itself is keyed on the tag only, not on the SSID actually connected.
- Copies held by the NetworkClient receive buffer and lwIP pbufs (a provision password in the TCP stack).
- The WebSocket listener and `link_sessions.cpp` (Track L; not in this diff).
- On Android: whether the SoftAP that stays up while the phone is associated after `provision` (rule 7) breaks the app's flow of reconnecting to the home network.
- Hardware rows (B-W.7, U-W.12, U-W.14): hardware-deferred.
