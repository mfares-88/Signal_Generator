#include "sig_codec/Crc32.h"

namespace sig {

// Bitwise, table-free: records are at most 1,247 bytes and a table would be static storage.
uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc) noexcept {
  uint32_t c = ~crc;
  for (size_t i = 0; data != nullptr && i < len; ++i) {
    c ^= data[i];
    for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

}  // namespace sig
