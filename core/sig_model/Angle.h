#pragma once
#include <stdint.h>
namespace sig {
using Bam = uint16_t;                         // one unit = cycle / 65,536
constexpr uint32_t kBamPerCycle  = 65536u;
constexpr Bam      kBamHalfCycle = 0x8000u;
// Binary angle of the fraction num/den of a cycle: round half up, modulo one cycle. den == 0 -> 0.
constexpr Bam bamOfFraction(uint32_t num, uint32_t den) noexcept {
  return den == 0 ? Bam(0)
                  : Bam(((uint64_t(num) * 2u * kBamPerCycle) + den) / (uint64_t(den) * 2u));
}
}  // namespace sig
