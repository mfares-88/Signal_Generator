#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sig_edit/Ops.h"
namespace sig::edit {
struct Session {
  Profile  work;       // the profile being edited: always valid
  Profile  scratch;    // candidate storage
  Profile* hist;       // caller storage for `cap` snapshots
  uint16_t cap;        // >= 2
  uint16_t first;      // ring index of the oldest snapshot
  uint16_t count;      // snapshots held, 1..cap
  uint16_t pos;        // current snapshot, 0..count-1, counted from `first`
  uint32_t revision;   // +1 whenever `work` changes
};
Status sessionInit(Session* s, Profile* hist, uint16_t cap) noexcept;
Status sessionLoad(Session* s, const Profile& p) noexcept;
Status sessionDo(Session* s, const Op& op) noexcept;
bool   sessionUndo(Session* s) noexcept;
bool   sessionRedo(Session* s) noexcept;
bool   sessionCanUndo(const Session& s) noexcept;
bool   sessionCanRedo(const Session& s) noexcept;
}  // namespace sig::edit
