// Finished-drag gestures (plan 18, section 6.5). Standard library only, no heap.
#include "sig_edit/Tool.h"

namespace sig::edit {

Status sessionDrag(Session* s, ToolId tool, Snap snap, uint8_t ch,
                   uint32_t raw_down, uint32_t raw_up, uint32_t tolerance) noexcept {
  if (s == nullptr || ch >= kChannels || uint8_t(tool) > 2 || uint8_t(snap) > 3 ||
      raw_down > 65536u || raw_up > 65536u)
    return Status::BadArgument;
  Op op = {};
  op.ch = ch;
  if (tool == ToolId::MoveEdge) {
    const int32_t i = hitEdge(s->work, ch, raw_down, tolerance);
    if (i < 0) return Status::Ok;
    const uint32_t to = snapUnits(ch, raw_up, snap);
    op.code = OpCode::EdgeMove;
    op.index = uint16_t(i);
    op.a = to > 65535u ? 65535u : to;
    return sessionDo(s, op);
  }
  const uint32_t x = snapUnits(ch, raw_down, snap), y = snapUnits(ch, raw_up, snap);
  const uint32_t lo = x < y ? x : y, hi = x < y ? y : x;
  if (lo == hi) return Status::Ok;
  op.code = OpCode::PaintLevel;
  op.a = lo;
  op.b = hi;
  op.c = tool == ToolId::PaintHigh ? 1u : 0u;
  return sessionDo(s, op);
}

}  // namespace sig::edit
