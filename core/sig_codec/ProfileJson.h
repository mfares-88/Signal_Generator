#pragma once
// Profile <-> interchange JSON v1 (plan 18, section 6.2). Standard library only, no heap, no floating point.
#include <stddef.h>
#include <stdint.h>
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
namespace sig {
constexpr size_t kMaxProfileJsonText  = 16384;   // profileToJson never writes more
constexpr size_t kMaxProfileJsonInput = 32768;   // profileFromJson refuses longer input
Status profileToJson(const Profile& p, char* out, size_t cap, size_t* len) noexcept;
Status profileFromJson(const char* text, size_t len, Profile* out) noexcept;
}  // namespace sig
