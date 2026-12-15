#pragma once
#include <stddef.h>
#include <stdint.h>
#include <type_traits>
#include "sig_model/Status.h"
namespace sig {
constexpr int    kChannels     = 3;       // 0 = CKP (domain 360 deg), 1 = CMP1, 2 = CMP2 (domain 720 deg)
constexpr size_t kMaxTextLen   = 63;      // key, name, tags: bytes, excluding the terminator
constexpr size_t kMaxPoolWords = 512;
enum class Mode       : uint8_t { Symmetric = 0, Missing = 1, Windows = 2 };
enum class SensorType : uint8_t { Hall = 0, Vr = 1, Optical = 2 };
enum class VrPolarity : uint8_t { Normal = 0, Inverted = 1 };
enum class ToothRef   : uint8_t { Centre = 0 };   // 1, 2, 3 are reserved in v1: BadSensor (D13)
enum class RunType    : uint8_t { Teeth = 0, Missing = 1, High = 2 };       // DSL letters t, m, h
struct Sensor  { SensorType type; VrPolarity polarity; ToothRef ref; };
struct Channel {
  bool     enabled;
  Mode     mode;
  Sensor   sensor;
  bool     invert;         // Hall line level inverted (the profile's invert mask)
  bool     initial_high;   // windows only: level just before angle 0
  uint16_t phase;          // channel-domain binary angle; positive = later
  uint16_t teeth;          // symmetric, missing: tooth positions per channel domain
  uint8_t  duty_num, duty_den;
  uint16_t word_count;     // missing: runs; windows: edges; symmetric: 0
};
struct Profile {
  char     key[kMaxTextLen + 1];    // NUL-terminated, 1..63 of [A-Za-z0-9_]
  char     name[kMaxTextLen + 1];   // NUL-terminated UTF-8 display name, 0..63 bytes
  char     tags[kMaxTextLen + 1];   // NUL-terminated UTF-8, 0..63 bytes; content defined in Phase 5
  Channel  ch[kChannels];
  uint16_t pool[kMaxPoolWords];     // channel 0's words, then channel 1's, then channel 2's
};
static_assert(std::is_trivially_copyable<Profile>::value, "Profile is a POD");
static_assert(sizeof(Profile) <= 1280, "Profile size budget");
constexpr uint16_t makeRun(RunType t, uint16_t count) noexcept {   // (type << 14) | count, count 1..16383
  return uint16_t((uint16_t(t) << 14) | count);
}
constexpr uint8_t  runTypeBits(uint16_t w) noexcept { return uint8_t(w >> 14); }   // 3 is invalid
constexpr uint16_t runCount(uint16_t w) noexcept { return uint16_t(w & 0x3FFFu); }
const uint16_t* channelWords(const Profile& p, int ch) noexcept;  // pool + sum of lower channels' word_count
uint16_t*       channelWords(Profile& p, int ch) noexcept;
uint16_t        cycleDegrees(const Profile& p) noexcept;          // 720 if CMP1 or CMP2 enabled, else 360
bool            utf8WellFormed(const uint8_t* s, size_t len) noexcept;
Status          checkKeyBytes(const uint8_t* s, size_t len) noexcept;    // Ok or BadKey
Status          checkTextBytes(const uint8_t* s, size_t len) noexcept;   // Ok or BadText
Status          validateProfile(const Profile& p) noexcept;
bool            profilesEqual(const Profile& a, const Profile& b) noexcept;   // field by field; never memcmp two Profiles
}  // namespace sig
