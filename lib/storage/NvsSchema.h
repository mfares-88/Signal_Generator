// NvsSchema.h - schema version, key names and migration order for the "siggen" NVS namespace
// (cycle 14, rev 2). Header-only; includes <stdint.h> only; no ESP-IDF symbol, so it builds on the PC.
//
// Versions: 1 = first schema (commit d6d5eb3). 2 = found on one bench board, never written by
// any firmware in this repository; treated as 1. 3 = compression keys retired (this file).
#pragma once
#include <stdint.h>

namespace nvs_schema {

constexpr uint8_t kVersion = 3;

constexpr const char* kKeySchemaVersion = "schema_ver";   // u8
constexpr const char* kKeyMigFrom       = "mig_from";     // u8: version found by the last migration

// Keys this firmware reads or writes. A new key may be added without a version change.
constexpr const char* const kLiveKeys[] = {
    "schema_ver", "pattern_key", "rpm", "invert_mask",
    "sweep_low", "sweep_high", "sweep_mode", "sweep_int_us", "mig_from"};
constexpr unsigned kLiveKeyCount = sizeof(kLiveKeys) / sizeof(kLiveKeys[0]);

// Keys erased by the migration to version 3. These names must never be used again.
constexpr const char* const kRetiredKeys[] = {
    "comp_en", "comp_cyl", "comp_thresh", "comp_peak", "comp_dyn"};
constexpr unsigned kRetiredKeyCount = sizeof(kRetiredKeys) / sizeof(kRetiredKeys[0]);

enum class Action : uint8_t {
  Stamp,     // no schema_ver key: erase retired keys, write kVersion
  Current,   // stored == kVersion: erase retired keys if any came back
  Migrate,   // stored <  kVersion: erase retired keys, record the old version, write kVersion
  Newer,     // stored >  kVersion: read the keys this firmware knows; write nothing at boot
  Untouched  // schema_ver could not be read: write nothing at boot
};

enum class VersionRead : uint8_t { Ok, Absent, Error };

constexpr Action decide(VersionRead r, uint8_t stored) noexcept {
  return r == VersionRead::Error    ? Action::Untouched
         : r == VersionRead::Absent ? Action::Stamp
         : stored == kVersion       ? Action::Current
         : stored <  kVersion       ? Action::Migrate
                                    : Action::Newer;
}

struct SettleResult {
  bool    ok;           // every step that was issued succeeded
  bool    wrote;        // at least one erase or write was issued
  uint8_t erased;       // retired keys that were present and erased
  uint8_t missing;      // retired keys that were already absent
  int8_t  failed_step;  // -1 none; 0..4 erase of kRetiredKeys[i]; 5 mig_from; 6 schema_ver; 7 commit
};

// Store must provide:
//   int  eraseKey(const char* key);          0 = erased, 1 = was not present, < 0 = error
//   bool setU8(const char* key, uint8_t v);
//   bool commit();
// Runs at every boot. Newer and Untouched issue nothing. Every other action erases the
// retired keys first, so a key written back by an older firmware is removed again. Migrate
// then records the old version. Stamp and Migrate write the new version last. commit() is
// called only when something was erased or written.
// A failure at steps 0..6 leaves schema_ver untouched, so the next boot repeats the work;
// repeating it is harmless (an absent key counts as missing). If only the commit (step 7)
// fails, every earlier step has been issued and the store may already hold the new version.
// No live key other than mig_from and schema_ver is written.
template <class Store>
SettleResult settle(Store& st, Action a, uint8_t stored) {
  SettleResult r{false, false, 0, 0, -1};
  if (a == Action::Newer || a == Action::Untouched) { r.ok = true; return r; }
  for (unsigned i = 0; i < kRetiredKeyCount; ++i) {
    const int e = st.eraseKey(kRetiredKeys[i]);
    if (e == 0)      { ++r.erased; r.wrote = true; }
    else if (e == 1) ++r.missing;
    else { r.failed_step = (int8_t)i; return r; }
  }
  if (a == Action::Migrate) {
    r.wrote = true;
    if (!st.setU8(kKeyMigFrom, stored)) { r.failed_step = 5; return r; }
  }
  if (a != Action::Current) {
    r.wrote = true;
    if (!st.setU8(kKeySchemaVersion, kVersion)) { r.failed_step = 6; return r; }
  }
  if (r.wrote && !st.commit()) { r.failed_step = 7; return r; }
  r.ok = true;
  return r;
}

}  // namespace nvs_schema
