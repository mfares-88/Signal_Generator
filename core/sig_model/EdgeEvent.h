#pragma once
#include <stdint.h>
#include <type_traits>
namespace sig {
struct EdgeEvent { uint16_t angle; uint8_t state; uint8_t rsvd; };   // 4 bytes
static_assert(sizeof(EdgeEvent) == 4 && alignof(EdgeEvent) == 2, "EdgeEvent layout");
static_assert(std::is_trivially_copyable<EdgeEvent>::value, "EdgeEvent is a POD");
namespace line {
constexpr uint8_t kHallCkp = 0x01, kHallCmp1 = 0x02, kHallCmp2 = 0x04;
constexpr uint8_t kVrCkpPos = 0x08, kVrCkpNeg = 0x10, kVrCmpPos = 0x20, kVrCmpNeg = 0x40;
constexpr uint8_t kHallMask = 0x07, kVrMask = 0x78, kAllMask = 0x7F;
}  // namespace line
}  // namespace sig
