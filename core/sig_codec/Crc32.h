#pragma once
#include <stddef.h>
#include <stdint.h>
namespace sig {
// CRC-32/ISO-HDLC (reflected, polynomial 0xEDB88320, init and final XOR 0xFFFFFFFF; zlib.crc32).
// Chainable: crc32(b, nb, crc32(a, na)) == crc32(a ++ b). crc32(nullptr, 0) == 0.
uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc = 0) noexcept;
}  // namespace sig
