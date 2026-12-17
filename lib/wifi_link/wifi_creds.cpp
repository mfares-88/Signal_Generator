// lib/wifi_link/wifi_creds.cpp — Cycle 7, Agent F; cycle 20 (plan 20 §6.10). See wifi_creds.h.
//
// API checked against arduino-esp32 3.3.13 (Preferences.h:47-87): remove(key), isKey(key),
// putString returns the bytes written (0: failure), getString(key, buf, maxLen).

#include "wifi_creds.h"

#include <string.h>

#include <Preferences.h>

#include "app_core/Net.h"

namespace {
constexpr const char* kNs        = "wifi";   // distinct from "siggen" (D6)
constexpr const char* kKeySsid   = "ssid";
constexpr const char* kKeyPass   = "pass";
constexpr const char* kKeyProv   = "prov";
constexpr const char* kKeyAppw   = "appw";   // cycle 20: the SoftAP password
}  // namespace

namespace WifiCreds {

bool load(char* ssid, size_t ssidLen, char* pass, size_t passLen) {
  if (ssid && ssidLen) ssid[0] = '\0';
  if (pass && passLen) pass[0] = '\0';

  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/true)) return false;

  const bool provisioned = prefs.getBool(kKeyProv, false);
  if (!provisioned) { prefs.end(); return false; }

  // getString writes a NUL-terminated string and returns the byte count.
  if (ssid && ssidLen) prefs.getString(kKeySsid, ssid, ssidLen);
  if (pass && passLen) prefs.getString(kKeyPass, pass, passLen);
  prefs.end();

  return ssid && ssid[0] != '\0';
}

bool save(const char* ssid, const char* pass) {
  if (!ssid || ssid[0] == '\0') return false;

  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/false)) return false;

  prefs.putString(kKeySsid, ssid);
  prefs.putString(kKeyPass, pass ? pass : "");
  prefs.putBool(kKeyProv, true);
  prefs.end();
  return true;
}

// The three station keys only (plan 20 §6.10, A-W2): load() and isProvisioned() read prov first,
// so with the keys gone they return false exactly as after a namespace clear. appw stays.
void clear() {
  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/false)) return;
  if (prefs.isKey(kKeySsid)) prefs.remove(kKeySsid);
  if (prefs.isKey(kKeyPass)) prefs.remove(kKeyPass);
  if (prefs.isKey(kKeyProv)) prefs.remove(kKeyProv);
  prefs.end();
}

bool isProvisioned() {
  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/true)) return false;
  const bool p = prefs.getBool(kKeyProv, false);
  prefs.end();
  return p;
}

bool loadApPass(char* out, size_t cap) {
  if (!out || cap == 0) return false;
  out[0] = '\0';
  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/true)) return false;
  // isKey first: getString of an absent key prints an error line (Preferences.cpp, getString).
  const bool present = prefs.isKey(kKeyAppw) && prefs.getString(kKeyAppw, out, cap) > 0;
  prefs.end();
  if (present && app::apPassValid(out)) return true;
  app::secureZero(out, cap);
  return false;
}

bool saveApPass(const char* pass) {
  if (!app::apPassValid(pass)) return false;
  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/false)) return false;
  const size_t written = prefs.putString(kKeyAppw, pass);
  prefs.end();
  return written == strlen(pass);
}

}  // namespace WifiCreds
