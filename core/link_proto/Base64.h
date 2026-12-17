// core/link_proto/Base64.h - strict base64 for the record on the wire (cycle 20, plan 20 section 6.5).
// RFC 4648 section 4: the standard alphabet, '=' padding to a multiple of 4, no whitespace, and zero
// trailing bits (the one canonical text of every byte string). No allocation.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace linkp {

constexpr size_t b64EncodedLen(size_t n) { return (n + 2) / 3 * 4; }

// Writes b64EncodedLen(n) characters (no terminator). Returns that length, or 0 when cap is smaller
// (nothing is written then) and for n == 0.
size_t b64Encode(const uint8_t* src, size_t n, char* dst, size_t cap);

// False on any malformation (the whole text is checked, also the part beyond cap). On true, *out_len
// is the decoded length; only the first min(out_len, cap) bytes are written, so a caller finds "too
// long" by out_len > cap. dst may be null when cap is 0.
bool b64Decode(const char* s, size_t n, uint8_t* dst, size_t cap, size_t* out_len);

}  // namespace linkp
