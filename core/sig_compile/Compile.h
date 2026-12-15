#pragma once
// Profile compiler (plan 13, section 6.6). Pure C++: standard library only, no heap.
#include <stddef.h>
#include <stdint.h>
#include "sig_compile/Events.h"
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"
#include "sig_model/Status.h"

namespace sig {
struct CompileOptions { bool vr_ckp = false; uint8_t vr_cam = 0; };   // vr_cam: 0 none, 1 = CMP1, 2 = CMP2
struct CompileInfo    { size_t count; uint16_t cycle_deg; };
size_t compileWorkBound(const Profile& p, const CompileOptions& opt) noexcept;
Status compileProfile(const Profile& p, const CompileOptions& opt,
                      EdgeEvent* out, size_t cap, CompileInfo* info) noexcept;
}  // namespace sig
