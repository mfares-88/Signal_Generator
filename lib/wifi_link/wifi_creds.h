// lib/wifi_link/wifi_creds.h — Cycle 7, Agent F; cycle 20 (plan 20 §6.10): the SoftAP password.
//
// Thin Preferences (NVS) wrapper for WiFi STA credentials, stored in a
// namespace ("wifi") DISTINCT from the existing "siggen" namespace (plan D6).
// ~100 B; fits the existing `nvs` partition — no resize.
// Cycle 20: the board's random SoftAP password lives in the same namespace under the key "appw".

#pragma once

#include <stddef.h>

namespace WifiCreds {

// Max stored lengths (SSID <= 32, WPA2 passphrase <= 63 per 802.11) + NUL.
static constexpr size_t SSID_BUFLEN = 33;
static constexpr size_t PASS_BUFLEN = 64;

// Load the provisioned SSID/pass into the caller's buffers. Returns true
// only when a provisioned flag is set AND a non-empty SSID was read.
// On false, ssid/pass are set to empty strings.
bool load(char* ssid, size_t ssidLen, char* pass, size_t passLen);

// Persist SSID + pass and set provisioned=true. Returns true on success.
bool save(const char* ssid, const char* pass);

// Removes the station keys ssid, pass and prov, one by one (forgetWifi, FORGET). The SoftAP
// password (appw) and every other key of the namespace stay.
void clear();

// True iff a provisioned flag is currently set in NVS.
bool isProvisioned();

// Cycle 20. The stored SoftAP password: true only when the key exists and holds 8..63 printable
// ASCII (app::apPassValid); otherwise out = "" and false.
bool loadApPass(char* out, size_t cap);
// Stores the SoftAP password (8..63 printable ASCII). False: refused or not written.
bool saveApPass(const char* pass);

}  // namespace WifiCreds
