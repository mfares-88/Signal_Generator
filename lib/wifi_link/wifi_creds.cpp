// lib/wifi_link/wifi_creds.cpp — Cycle 7, Agent F; cycle 20 (plan 20 §6.10). See wifi_creds.h.
//
// API checked against arduino-esp32 3.3.13 (Preferences.h:47-87, Preferences.cpp): remove(key) checks
// nvs_erase_key and nvs_commit (:87-102), isKey(key) (:352), putString returns the bytes written
// (0: failure), putBytes checks nvs_set_blob and nvs_commit and returns 0 on either failure
// (:289-304), getBytes returns the stored length, 0 when it exceeds maxLen (:562-577),
// getString(key, buf, maxLen) returns 0 when the value does not fit (:480-500).

#include "wifi_creds.h"

#include <string.h>

#include <Preferences.h>

#include "app_core/Net.h"

namespace {
constexpr const char* kNs        = "wifi";   // distinct from "siggen" (D6)
constexpr const char* kKeyCred   = "cred";   // cycle 20 G-R: the station pair, one item
constexpr const char* kKeySsid   = "ssid";   // cycle 7 keys: read when no valid record exists
constexpr const char* kKeyPass   = "pass";
constexpr const char* kKeyProv   = "prov";
constexpr const char* kKeyAppw   = "appw";   // cycle 20: the SoftAP password
constexpr uint8_t     kCredVer   = 1;

// The stored record. Fixed size, both strings terminated inside their arrays.
struct CredRec {
  uint8_t ver;
  uint8_t rsv[3];
  char    ssid[WifiCreds::SSID_BUFLEN];
  char    pass[WifiCreds::PASS_BUFLEN];
};

bool recValid(const CredRec& r) {
  return r.ver == kCredVer && r.ssid[0] != '\0' && memchr(r.ssid, '\0', sizeof r.ssid) != nullptr &&
         memchr(r.pass, '\0', sizeof r.pass) != nullptr;
}

// Bounded copy, always terminated.
void copyOut(char* dst, size_t cap, const char* src) {
  if (!dst || cap == 0) return;
  const size_t n = strnlen(src, cap - 1);
  memcpy(dst, src, n);
  dst[n] = '\0';
}

// The record, when present and valid. rec is wiped on false.
bool readRec(Preferences& prefs, CredRec* rec) {
  const bool ok = prefs.isKey(kKeyCred) && prefs.getBytes(kKeyCred, rec, sizeof *rec) == sizeof *rec &&
                  recValid(*rec);
  if (!ok) app::secureZero(rec, sizeof *rec);
  return ok;
}
}  // namespace

namespace WifiCreds {

bool load(char* ssid, size_t ssidLen, char* pass, size_t passLen) {
  if (ssid && ssidLen) ssid[0] = '\0';
  if (pass && passLen) pass[0] = '\0';

  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/true)) return false;

  CredRec rec;
  if (readRec(prefs, &rec)) {
    copyOut(ssid, ssidLen, rec.ssid);
    copyOut(pass, passLen, rec.pass);
    app::secureZero(&rec, sizeof rec);
  } else if (prefs.isKey(kKeyProv) && prefs.getBool(kKeyProv, false)) {
    // getString writes a NUL-terminated string and returns the byte count.
    if (ssid && ssidLen) prefs.getString(kKeySsid, ssid, ssidLen);
    if (pass && passLen && prefs.isKey(kKeyPass)) prefs.getString(kKeyPass, pass, passLen);
  }
  prefs.end();

  return ssid && ssid[0] != '\0';
}

// One nvs_set_blob and its commit, both checked (Preferences::putBytes). Only after that succeeded
// are the cycle-7 keys removed; a failure there leaves them unread, because load() reads the
// record first, and clear() removes them later.
bool save(const char* ssid, const char* pass) {
  if (!ssid || ssid[0] == '\0') return false;
  if (strnlen(ssid, SSID_BUFLEN) >= SSID_BUFLEN) return false;
  if (pass && strnlen(pass, PASS_BUFLEN) >= PASS_BUFLEN) return false;

  CredRec rec;
  app::secureZero(&rec, sizeof rec);
  rec.ver = kCredVer;
  copyOut(rec.ssid, sizeof rec.ssid, ssid);
  copyOut(rec.pass, sizeof rec.pass, pass ? pass : "");

  Preferences prefs;
  bool ok = prefs.begin(kNs, /*readOnly=*/false);
  if (ok) ok = prefs.putBytes(kKeyCred, &rec, sizeof rec) == sizeof rec;
  app::secureZero(&rec, sizeof rec);
  if (ok) {
    if (prefs.isKey(kKeySsid)) (void)prefs.remove(kKeySsid);
    if (prefs.isKey(kKeyPass)) (void)prefs.remove(kKeyPass);
    if (prefs.isKey(kKeyProv)) (void)prefs.remove(kKeyProv);
  }
  prefs.end();
  return ok;
}

// The station keys only (plan 20 §6.10, A-W2): the record and the three cycle-7 keys. appw stays.
void clear() {
  Preferences prefs;
  if (!prefs.begin(kNs, /*readOnly=*/false)) return;
  if (prefs.isKey(kKeyCred)) prefs.remove(kKeyCred);
  if (prefs.isKey(kKeySsid)) prefs.remove(kKeySsid);
  if (prefs.isKey(kKeyPass)) prefs.remove(kKeyPass);
  if (prefs.isKey(kKeyProv)) prefs.remove(kKeyProv);
  prefs.end();
}

bool isProvisioned() {
  char s[SSID_BUFLEN];
  char k[PASS_BUFLEN];
  const bool p = load(s, sizeof s, k, sizeof k);
  app::secureZero(k, sizeof k);
  app::secureZero(s, sizeof s);
  return p;
}

ApPassLoad loadApPass(char* out, size_t cap) {
  if (!out || cap == 0) return ApPassLoad::Invalid;
  out[0] = '\0';
  Preferences prefs;
  // The namespace does not exist before its first write: nothing is stored.
  if (!prefs.begin(kNs, /*readOnly=*/true)) return ApPassLoad::Absent;
  // isKey first: getString of an absent key prints an error line (Preferences.cpp, getString).
  const bool present = prefs.isKey(kKeyAppw);
  const bool got = present && prefs.getString(kKeyAppw, out, cap) > 0;
  prefs.end();
  if (!present) return ApPassLoad::Absent;
  if (got && app::apPassValid(out)) return ApPassLoad::Valid;
  app::secureZero(out, cap);
  return ApPassLoad::Invalid;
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
