// lib/wifi_link/wifi_creds.h — Cycle 7, Agent F; cycle 20 (plan 20 §6.10): the SoftAP password.
//
// Thin Preferences (NVS) wrapper for WiFi STA credentials, stored in a
// namespace ("wifi") DISTINCT from the existing "siggen" namespace (plan D6).
// ~100 B; fits the existing `nvs` partition — no resize.
// Cycle 20: the board's random SoftAP password lives in the same namespace under the key "appw".
// Cycle 20 G-R (secrets 1): the station pair is ONE NVS item (key "cred"), written by one
// nvs_set_blob. NVS replaces one item atomically (the new item is written, then the old one erased;
// a power cut loses at most the item being written: IDF nvs_flash.rst "power off ... at any point",
// nvs_storage.cpp Storage::writeItem), but it has no transaction over several keys and nvs_commit
// is not one either (nvs.h: "Individual implementations may write to storage at other times").
// So a failed or interrupted save leaves the previous pair whole. The cycle-7 keys ssid/pass/prov
// are still read when no valid record exists (boards provisioned before this change).

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace WifiCreds {

// Max stored lengths (SSID <= 32, WPA2 passphrase <= 63 per 802.11) + NUL.
static constexpr size_t SSID_BUFLEN = 33;
static constexpr size_t PASS_BUFLEN = 64;

// Load the stored SSID/pass into the caller's buffers: the record "cred" when it is valid, else the
// cycle-7 keys when their provisioned flag is set. True only when a non-empty SSID was read.
// On false, ssid/pass are set to empty strings.
bool load(char* ssid, size_t ssidLen, char* pass, size_t passLen);

// Persist SSID + pass as one record. True only when the record and its commit were written
// (Preferences::putBytes checks both, Preferences.cpp:289-304). False: nothing changed, the
// previous pair is still the stored one.
bool save(const char* ssid, const char* pass);

// Removes the station record and the cycle-7 keys ssid, pass and prov (forgetWifi, FORGET). The
// SoftAP password (appw) and every other key of the namespace stay.
void clear();

// True iff load() would return true.
bool isProvisioned();

// Cycle 20. The stored SoftAP password. Valid: the key holds 8..63 printable ASCII
// (app::apPassValid), copied to out. Absent: no key (first boot), out = "". Invalid: the key exists
// but its value is unusable, out = "" (D-W5: the SoftAP is not started; nothing is generated over it).
enum class ApPassLoad : uint8_t { Absent, Valid, Invalid };
ApPassLoad loadApPass(char* out, size_t cap);
// Stores the SoftAP password (8..63 printable ASCII). False: refused or not written.
bool saveApPass(const char* pass);

}  // namespace WifiCreds
