#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
namespace sig::edit {
enum class Snap : uint8_t { Free = 0, DegHalf = 1, Deg1 = 2, Deg5 = 3 };
uint16_t domainDegrees(uint8_t ch) noexcept;                        // 360 (ch 0), 720 (other ch < kChannels), 0 otherwise
uint32_t snapUnits(uint8_t ch, uint32_t raw, Snap mode) noexcept;   // 0..65536
uint32_t unitsFromMilliDeg(uint8_t ch, uint32_t mdeg) noexcept;     // 0..65536
uint32_t milliDegFromUnits(uint8_t ch, uint32_t units) noexcept;
Status   domainEdges(const Profile& p, uint8_t ch, uint16_t* out, size_t cap,
                     size_t* count, bool* initial_high) noexcept;
int32_t  hitEdge(const Profile& p, uint8_t ch, uint32_t raw, uint32_t tolerance) noexcept;   // -1: none
bool     windowsTooFine(const Profile& p, uint8_t ch) noexcept;
Status   vrCheck(const Profile& p, EdgeEvent* work, size_t cap) noexcept;
}  // namespace sig::edit
