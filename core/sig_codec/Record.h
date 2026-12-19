#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sig_codec/Crc32.h"
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
namespace sig {
constexpr size_t kMinRecordBytes = 16, kMaxRecordBytes = 1247;
size_t   encodedSize(const Profile& p) noexcept;                               // 0 if the profile is invalid
Status   encodeProfile(const Profile& p, uint8_t* out, size_t cap, size_t* len) noexcept;
Status   decodeProfile(const uint8_t* rec, size_t len, Profile* out) noexcept;
}  // namespace sig
