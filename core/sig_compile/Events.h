#pragma once
// Event-list functions (plan 13, section 6.3). Pure C++: standard library only, no heap.
#include <stddef.h>
#include <stdint.h>
#include "sig_model/Angle.h"
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"
#include "sig_model/Status.h"

namespace sig {
Status   checkEvents(const EdgeEvent* ev, size_t n) noexcept;              // Ok or BadEvents (BadArgument: null)
uint8_t  stateAt(const EdgeEvent* ev, size_t n, Bam angle) noexcept;       // valid list assumed; n == 0 -> 0; O(log n)
uint32_t minEventGap(const EdgeEvent* ev, size_t n) noexcept;              // smallest cyclic spacing; 65536 if n <= 1
Status   tableToEvents(const uint8_t* table, uint32_t slot_count,
                       EdgeEvent* out, size_t cap, size_t* count) noexcept;
Status   eventsToTable(const EdgeEvent* ev, size_t n,
                       uint32_t slot_count, uint8_t* table_out) noexcept;  // writes slot_count bytes
Status   shiftLines(EdgeEvent* ev, size_t n, size_t cap,
                    uint8_t line_mask, Bam delta, size_t* count) noexcept; // in place
enum class VrPair : uint8_t { Ckp = 0, Cmp = 1 };
struct VrSpec { uint8_t src_line; bool src_inverted; VrPair pair; VrPolarity polarity; };
Status   addVrLines(EdgeEvent* ev, size_t n, size_t cap,
                    const VrSpec& spec, size_t* count) noexcept;           // in place, section 6.7 (body: G5)
}  // namespace sig
