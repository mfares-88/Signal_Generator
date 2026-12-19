// core/link_ws/Sha1.h - SHA-1 for the WebSocket accept key (cycle 20, plan 20 section 6.6, D-L3).
// Not used for anything that needs collision resistance. No allocation.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ws {

void sha1(const uint8_t* data, size_t n, uint8_t out[20]);

}  // namespace ws
