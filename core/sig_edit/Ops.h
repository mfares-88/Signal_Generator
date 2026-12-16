#pragma once
// Editing operations on a profile (plan 18, section 6.3). Standard library only, no heap.
#include <stddef.h>
#include <stdint.h>
#include "sig_model/Profile.h"
#include "sig_model/Status.h"
namespace sig::edit {
enum class OpCode : uint8_t {
  SetEnabled = 0, SetMode = 1, SetTeeth = 2, SetDuty = 3, SetPhase = 4, SetInvert = 5,
  SetSensor = 7, RunInsert = 8, RunSet = 9, RunDelete = 10, PaintLevel = 12, EdgeMove = 14,
  SetKey = 16, SetName = 17
};   // 6, 11, 13, 15, 18 are kept for later gates; today they are BadArgument like any other value
constexpr uint32_t kMinWindowUnitsCkp = 4, kMinWindowUnitsCmp = 2;
struct Op {
  OpCode      code;
  uint8_t     ch;         // 0..2; unused by SetKey and SetName
  uint16_t    index;      // run or edge index
  uint32_t    a, b, c;    // arguments, table below
  const char* text;       // SetKey, SetName: bytes, not terminated
  uint16_t    text_len;
};
void   defaultProfile(Profile* out) noexcept;
Status apply(Profile& p, const Op& op, Profile& scratch) noexcept;
}  // namespace sig::edit
