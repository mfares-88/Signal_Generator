#pragma once
#include <stdint.h>
#include "sig_edit/Session.h"
#include "sig_edit/View.h"
namespace sig::edit {
enum class ToolId : uint8_t { PaintHigh = 0, PaintLow = 1, MoveEdge = 2 };
Status sessionDrag(Session* s, ToolId tool, Snap snap, uint8_t ch,
                   uint32_t raw_down, uint32_t raw_up, uint32_t tolerance) noexcept;
}  // namespace sig::edit
