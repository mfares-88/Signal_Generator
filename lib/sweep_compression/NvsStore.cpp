// lib/sweep_compression/NvsStore.cpp
//
// M3.5 implementation. See NvsStore.h header for the contract.
//
// Uses the ESP-IDF NVS C API directly (not Arduino `Preferences`) so the
// schema-version handling, partial-write recovery, and migration path are
// explicit. Both the S3 (esp32-s3-n4r8) and WROOM (esp32-wroom32d) envs
// ship NVS in their default partition layout — no build flag required.

#include "NvsStore.h"

#include <stdio.h>
#include <string.h>

#include <Arduino.h>            // Serial (logging only)
#include "nvs.h"
#include "nvs_flash.h"

// ---- Canonical globals (single owner) -----------------------------------

char     g_pattern_key[NvsStore::PATTERN_KEY_BUFLEN] = {0};
uint32_t g_rpm              = NvsStore::DEFAULT_RPM;
uint8_t  g_invert_mask      = NvsStore::DEFAULT_INVERT_MASK;

uint16_t g_sweep_low_rpm    = NvsStore::DEFAULT_SWEEP_LOW_RPM;
uint16_t g_sweep_high_rpm   = NvsStore::DEFAULT_SWEEP_HIGH_RPM;
uint8_t  g_sweep_mode       = NvsStore::DEFAULT_SWEEP_MODE;
uint32_t g_sweep_interval_us = NvsStore::DEFAULT_SWEEP_INTERVAL_US;

namespace {

// ESP-IDF NVS namespace identifier (max 15 chars + NUL).
constexpr const char* kNs = "siggen";

// Key names come from NvsSchema.h. Adding a key needs no version change;
// removing or retyping one does. The static_asserts below pin each name to
// its slot in nvs_schema::kLiveKeys, so a reordering there fails the build.
constexpr bool keyIs(const char* a, const char* b) {
    return (*a == *b) && (*a == '\0' || keyIs(a + 1, b + 1));
}

constexpr const char* kKeySchemaVersion = nvs_schema::kKeySchemaVersion;
constexpr const char* kKeyMigFrom       = nvs_schema::kKeyMigFrom;
constexpr const char* kKeyPatternKey    = nvs_schema::kLiveKeys[1];
constexpr const char* kKeyRpm           = nvs_schema::kLiveKeys[2];
constexpr const char* kKeyInvertMask    = nvs_schema::kLiveKeys[3];

constexpr const char* kKeySweepLow      = nvs_schema::kLiveKeys[4];
constexpr const char* kKeySweepHigh     = nvs_schema::kLiveKeys[5];
constexpr const char* kKeySweepMode     = nvs_schema::kLiveKeys[6];
constexpr const char* kKeySweepInterval = nvs_schema::kLiveKeys[7];

static_assert(nvs_schema::kLiveKeyCount == 9, "NvsSchema.h live key list changed");
static_assert(keyIs(nvs_schema::kLiveKeys[0], "schema_ver"),   "kLiveKeys[0]");
static_assert(keyIs(kKeyPatternKey,    "pattern_key"),         "kLiveKeys[1]");
static_assert(keyIs(kKeyRpm,           "rpm"),                 "kLiveKeys[2]");
static_assert(keyIs(kKeyInvertMask,    "invert_mask"),         "kLiveKeys[3]");
static_assert(keyIs(kKeySweepLow,      "sweep_low"),           "kLiveKeys[4]");
static_assert(keyIs(kKeySweepHigh,     "sweep_high"),          "kLiveKeys[5]");
static_assert(keyIs(kKeySweepMode,     "sweep_mode"),          "kLiveKeys[6]");
static_assert(keyIs(kKeySweepInterval, "sweep_int_us"),        "kLiveKeys[7]");
static_assert(keyIs(nvs_schema::kLiveKeys[8], "mig_from"),     "kLiveKeys[8]");

// nvs_schema::settle() store over an open read-write handle (nvs.h:233,
// :542, :577). Maps nvs_erase_key: ESP_OK -> 0, ESP_ERR_NVS_NOT_FOUND -> 1,
// anything else -> -1.
struct HandleStore {
    nvs_handle_t h;
    int eraseKey(const char* key) {
        const esp_err_t e = nvs_erase_key(h, key);
        return e == ESP_OK ? 0 : (e == ESP_ERR_NVS_NOT_FOUND ? 1 : -1);
    }
    bool setU8(const char* key, uint8_t v) { return nvs_set_u8(h, key, v) == ESP_OK; }
    bool commit() { return nvs_commit(h) == ESP_OK; }
};

// Read-back of schema_ver / mig_from after settle(); -1 = absent or unreadable.
int s_stored_schema = -1;
int s_migrated_from = -1;

int readU8OrMinus1(nvs_handle_t h, const char* key) {
    uint8_t v = 0;
    return nvs_get_u8(h, key, &v) == ESP_OK ? (int)v : -1;
}

bool s_flash_inited = false;
bool s_ready        = false;

// Debounced RPM commit state. setRpmDebounced() updates these from the
// caller task (typically the manager task draining the LVGL command
// queue); tickRpmDebounce() polls them. Marked volatile so a
// hypothetical future reader on another core sees the latest snapshot —
// access is otherwise expected from a single task.
volatile uint32_t s_pending_rpm        = 0;
volatile bool     s_rpm_pending        = false;
volatile uint32_t s_rpm_last_touch_ms  = 0;

// Open the namespace for read/write. Caller closes via nvs_close().
// Returns true on success.
bool openRw(nvs_handle_t* h) {
    if (!s_ready) return false;
    esp_err_t e = nvs_open(kNs, NVS_READWRITE, h);
    if (e != ESP_OK) {
        Serial.printf("[NVS] nvs_open(siggen, RW) failed: 0x%x\n", (unsigned)e);
        return false;
    }
    return true;
}

bool openRo(nvs_handle_t* h) {
    if (!s_ready) return false;
    esp_err_t e = nvs_open(kNs, NVS_READONLY, h);
    if (e != ESP_OK) {
        // ESP_ERR_NVS_NOT_FOUND is normal on first boot — quietly bail.
        if (e != ESP_ERR_NVS_NOT_FOUND) {
            Serial.printf("[NVS] nvs_open(siggen, RO) failed: 0x%x\n", (unsigned)e);
        }
        return false;
    }
    return true;
}

bool commitAndClose(nvs_handle_t h, const char* tag) {
    esp_err_t e = nvs_commit(h);
    nvs_close(h);
    if (e != ESP_OK) {
        Serial.printf("[NVS] commit failed (%s): 0x%x\n", tag, (unsigned)e);
        return false;
    }
    return true;
}

// One-shot u8 / u32 setters used by both the public API and
// saveAllFromGlobals().
bool nvsSetU8(const char* key, uint8_t v) {
    nvs_handle_t h;
    if (!openRw(&h)) return false;
    esp_err_t e = nvs_set_u8(h, key, v);
    if (e != ESP_OK) {
        Serial.printf("[NVS] set_u8(%s) failed: 0x%x\n", key, (unsigned)e);
        nvs_close(h);
        return false;
    }
    return commitAndClose(h, key);
}

bool nvsSetU16(const char* key, uint16_t v) {
    nvs_handle_t h;
    if (!openRw(&h)) return false;
    esp_err_t e = nvs_set_u16(h, key, v);
    if (e != ESP_OK) {
        Serial.printf("[NVS] set_u16(%s) failed: 0x%x\n", key, (unsigned)e);
        nvs_close(h);
        return false;
    }
    return commitAndClose(h, key);
}

bool nvsSetU32(const char* key, uint32_t v) {
    nvs_handle_t h;
    if (!openRw(&h)) return false;
    esp_err_t e = nvs_set_u32(h, key, v);
    if (e != ESP_OK) {
        Serial.printf("[NVS] set_u32(%s) failed: 0x%x\n", key, (unsigned)e);
        nvs_close(h);
        return false;
    }
    return commitAndClose(h, key);
}

}  // namespace

namespace NvsStore {

bool begin() {
    if (s_ready) return true;

    if (!s_flash_inited) {
        esp_err_t e = nvs_flash_init();
        if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
            // Partition is corrupt or was written by a newer IDF. Erase
            // and retry — this is the standard ESP-IDF recovery path and
            // matches our "never block boot" rule.
            Serial.println("[NVS] flash needs erase; reformatting");
            nvs_flash_erase();
            e = nvs_flash_init();
        }
        if (e != ESP_OK) {
            Serial.printf("[NVS] nvs_flash_init failed: 0x%x\n", (unsigned)e);
            return false;
        }
        s_flash_inited = true;
    }

    nvs_handle_t h;
    esp_err_t e = nvs_open(kNs, NVS_READWRITE, &h);
    if (e != ESP_OK) {
        Serial.printf("[NVS] open(siggen) failed: 0x%x\n", (unsigned)e);
        return false;
    }

    // Schema settle (NvsSchema.h, plan 14 §6.8). Runs at every boot; a
    // failure is logged and never blocks boot.
    uint8_t stored = 0;
    const esp_err_t ve = nvs_get_u8(h, kKeySchemaVersion, &stored);
    const nvs_schema::VersionRead vr =
        ve == ESP_OK                ? nvs_schema::VersionRead::Ok
        : ve == ESP_ERR_NVS_NOT_FOUND ? nvs_schema::VersionRead::Absent
                                      : nvs_schema::VersionRead::Error;
    const nvs_schema::Action a = nvs_schema::decide(vr, stored);
    HandleStore store{h};
    const nvs_schema::SettleResult r = nvs_schema::settle(store, a, stored);

    if (!r.ok) {
        Serial.printf("[NVS] schema step %d failed; will retry at next boot\n",
                      (int)r.failed_step);
    } else {
        switch (a) {
            case nvs_schema::Action::Stamp:
                Serial.printf("[NVS] no schema_ver: stamped v%u; erased %u retired keys; "
                              "stored keys, if any, are read\n",
                              (unsigned)SCHEMA_VERSION, (unsigned)r.erased);
                break;
            case nvs_schema::Action::Current:
                if (r.erased != 0) {
                    Serial.printf("[NVS] schema v%u: erased %u retired keys left by an "
                                  "older firmware\n",
                                  (unsigned)SCHEMA_VERSION, (unsigned)r.erased);
                }
                break;
            case nvs_schema::Action::Migrate:
                Serial.printf("[NVS] schema v%u -> v%u: erased %u of %u retired keys; "
                              "pattern, rpm, invert and sweep keys kept\n",
                              (unsigned)stored, (unsigned)SCHEMA_VERSION,
                              (unsigned)r.erased, (unsigned)nvs_schema::kRetiredKeyCount);
                break;
            case nvs_schema::Action::Newer:
                Serial.printf("[NVS] schema v%u is newer than this firmware (v%u): stored "
                              "version left unchanged; known keys are read, unknown keys "
                              "ignored\n",
                              (unsigned)stored, (unsigned)SCHEMA_VERSION);
                break;
            case nvs_schema::Action::Untouched:
                Serial.printf("[NVS] schema_ver read error 0x%x: nothing written; known "
                              "keys are read\n",
                              (unsigned)ve);
                break;
        }
    }

    // Summary line at every boot, read back after settle().
    s_stored_schema = readU8OrMinus1(h, kKeySchemaVersion);
    s_migrated_from = readU8OrMinus1(h, kKeyMigFrom);
    // A lookup error other than NOT_FOUND says nothing about the key, so the
    // count is printed as "?" (unknown) instead of a number that may be low.
    unsigned retired_present = 0;
    bool retired_unknown = false;
    for (unsigned i = 0; i < nvs_schema::kRetiredKeyCount; ++i) {
        const esp_err_t fe = nvs_find_key(h, nvs_schema::kRetiredKeys[i], nullptr);
        if (fe == ESP_OK) {
            ++retired_present;
        } else if (fe != ESP_ERR_NVS_NOT_FOUND) {
            retired_unknown = true;
        }
    }
    char v_txt[8];
    char m_txt[8];
    char k_txt[8];
    if (s_stored_schema < 0) { strcpy(v_txt, "-"); }
    else { snprintf(v_txt, sizeof(v_txt), "%d", s_stored_schema); }
    if (s_migrated_from < 0) { strcpy(m_txt, "-"); }
    else { snprintf(m_txt, sizeof(m_txt), "%d", s_migrated_from); }
    if (retired_unknown) { strcpy(k_txt, "?"); }
    else { snprintf(k_txt, sizeof(k_txt), "%u", retired_present); }
    Serial.printf("[NVS] schema v%s mig_from=%s retired_keys=%s\n",
                  v_txt, m_txt, k_txt);

    nvs_close(h);
    s_ready = true;
    return true;
}

bool isReady() { return s_ready; }

int storedSchema() { return s_stored_schema; }
int migratedFrom() { return s_migrated_from; }

// ---- pattern_key (string) ----------------------------------------------

bool setPatternKey(const char* key) {
    if (!key) return false;
    nvs_handle_t h;
    if (!openRw(&h)) return false;
    esp_err_t e = nvs_set_str(h, kKeyPatternKey, key);
    if (e != ESP_OK) {
        Serial.printf("[NVS] set_str(pattern_key) failed: 0x%x\n", (unsigned)e);
        nvs_close(h);
        return false;
    }
    return commitAndClose(h, kKeyPatternKey);
}

bool getPatternKey(char* buf, size_t buflen) {
    if (!buf || buflen == 0) return false;
    nvs_handle_t h;
    if (!openRo(&h)) return false;

    size_t required = 0;
    esp_err_t e = nvs_get_str(h, kKeyPatternKey, nullptr, &required);
    if (e != ESP_OK || required == 0 || required > buflen) {
        nvs_close(h);
        return false;
    }
    e = nvs_get_str(h, kKeyPatternKey, buf, &required);
    nvs_close(h);
    return e == ESP_OK;
}

// ---- scalar setters/getters --------------------------------------------

bool setRpm(uint32_t rpm)              { return nvsSetU32(kKeyRpm, rpm); }
bool setInvertMask(uint8_t mask)       { return nvsSetU8(kKeyInvertMask, mask); }

bool getRpm(uint32_t* out) {
    if (!out) return false;
    nvs_handle_t h;
    if (!openRo(&h)) return false;
    esp_err_t e = nvs_get_u32(h, kKeyRpm, out);
    nvs_close(h);
    return e == ESP_OK;
}

// ---- Debounced RPM commit (Finding 6 persistence side) -----------------
//
// LVGL arc events fire at ~100 Hz; committing to NVS at that rate would
// chew through the 100k-write endurance budget and stall the manager
// task. We coalesce: record-and-stamp on every call, commit only after
// kRpmDebounceMs of quiet. tickRpmDebounce() is the polling site —
// Agent E wires it into the manager task loop.

void setRpmDebounced(uint32_t rpm) {
    s_pending_rpm       = rpm;
    s_rpm_pending       = true;
    s_rpm_last_touch_ms = millis();
}

void tickRpmDebounce() {
    if (!s_rpm_pending) return;
    const uint32_t now = millis();
    if ((now - s_rpm_last_touch_ms) >= kRpmDebounceMs) {
        const uint32_t v = s_pending_rpm;
        // Clear the flag first so a concurrent setRpmDebounced() during
        // the NVS commit re-arms cleanly instead of being lost.
        s_rpm_pending = false;
        setRpm(v);
    }
}

void flushPendingRpm() {
    if (!s_rpm_pending) return;
    const uint32_t v = s_pending_rpm;
    s_rpm_pending = false;
    setRpm(v);
}

bool getInvertMask(uint8_t* out) {
    if (!out) return false;
    nvs_handle_t h;
    if (!openRo(&h)) return false;
    esp_err_t e = nvs_get_u8(h, kKeyInvertMask, out);
    nvs_close(h);
    return e == ESP_OK;
}

// ---- Sweep --------------------------------------------------------------

bool setSweep(uint16_t low_rpm, uint16_t high_rpm, uint8_t mode,
              uint32_t interval_us) {
    nvs_handle_t h;
    if (!openRw(&h)) return false;
    esp_err_t e1 = nvs_set_u16(h, kKeySweepLow,      low_rpm);
    esp_err_t e2 = nvs_set_u16(h, kKeySweepHigh,     high_rpm);
    esp_err_t e3 = nvs_set_u8 (h, kKeySweepMode,     mode);
    esp_err_t e4 = nvs_set_u32(h, kKeySweepInterval, interval_us);
    if (e1 != ESP_OK || e2 != ESP_OK || e3 != ESP_OK || e4 != ESP_OK) {
        Serial.printf("[NVS] setSweep partial fail: 0x%x 0x%x 0x%x 0x%x\n",
                      (unsigned)e1, (unsigned)e2, (unsigned)e3, (unsigned)e4);
        nvs_close(h);
        return false;
    }
    return commitAndClose(h, "sweep_*");
}

bool getSweep(uint16_t* low_rpm, uint16_t* high_rpm, uint8_t* mode,
              uint32_t* interval_us) {
    if (!low_rpm || !high_rpm || !mode || !interval_us) return false;
    nvs_handle_t h;
    if (!openRo(&h)) return false;
    esp_err_t e1 = nvs_get_u16(h, kKeySweepLow,      low_rpm);
    esp_err_t e2 = nvs_get_u16(h, kKeySweepHigh,     high_rpm);
    esp_err_t e3 = nvs_get_u8 (h, kKeySweepMode,     mode);
    esp_err_t e4 = nvs_get_u32(h, kKeySweepInterval, interval_us);
    nvs_close(h);
    return e1 == ESP_OK && e2 == ESP_OK && e3 == ESP_OK && e4 == ESP_OK;
}

// ---- Bulk helpers -------------------------------------------------------

void loadAllToGlobals() {
    // Pattern key — string default if missing.
    char tmp[PATTERN_KEY_BUFLEN] = {0};
    if (getPatternKey(tmp, sizeof(tmp))) {
        strncpy(g_pattern_key, tmp, sizeof(g_pattern_key) - 1);
        g_pattern_key[sizeof(g_pattern_key) - 1] = '\0';
    } else {
        strncpy(g_pattern_key, DEFAULT_PATTERN_KEY, sizeof(g_pattern_key) - 1);
        g_pattern_key[sizeof(g_pattern_key) - 1] = '\0';
    }

    uint32_t rpm_v = 0;
    g_rpm = getRpm(&rpm_v) ? rpm_v : DEFAULT_RPM;

    uint8_t inv = 0;
    g_invert_mask = getInvertMask(&inv) ? inv : DEFAULT_INVERT_MASK;

    uint16_t s_lo = 0, s_hi = 0;
    uint8_t  s_mode = 0;
    uint32_t s_int = 0;
    if (getSweep(&s_lo, &s_hi, &s_mode, &s_int)) {
        g_sweep_low_rpm     = s_lo;
        g_sweep_high_rpm    = s_hi;
        g_sweep_mode        = s_mode;
        g_sweep_interval_us = s_int;
    } else {
        g_sweep_low_rpm     = DEFAULT_SWEEP_LOW_RPM;
        g_sweep_high_rpm    = DEFAULT_SWEEP_HIGH_RPM;
        g_sweep_mode        = DEFAULT_SWEEP_MODE;
        g_sweep_interval_us = DEFAULT_SWEEP_INTERVAL_US;
    }

    Serial.printf("[NVS] loaded: key='%s' rpm=%u inv=0x%02x sweep=(%u,%u,m=%u,%u)\n",
                  g_pattern_key, (unsigned)g_rpm, (unsigned)g_invert_mask,
                  (unsigned)g_sweep_low_rpm, (unsigned)g_sweep_high_rpm,
                  (unsigned)g_sweep_mode, (unsigned)g_sweep_interval_us);
}

void saveAllFromGlobals() {
    setPatternKey(g_pattern_key);
    setRpm(g_rpm);
    setInvertMask(g_invert_mask);
    setSweep(g_sweep_low_rpm, g_sweep_high_rpm, g_sweep_mode,
             g_sweep_interval_us);
}

}  // namespace NvsStore
