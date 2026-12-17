// Editing session: snapshot history (plan 18, section 6.4). Standard library only, no heap.
#include "sig_edit/Session.h"

namespace sig::edit {

namespace {
Profile& snap(Session* s, uint16_t j) noexcept { return s->hist[uint32_t(s->first + j) % s->cap]; }
const Profile& snapC(const Session* s, uint16_t j) noexcept { return s->hist[uint32_t(s->first + j) % s->cap]; }
}  // namespace

Status sessionInit(Session* s, Profile* hist, uint16_t cap) noexcept {
  if (s == nullptr || hist == nullptr || cap < 2) return Status::BadArgument;
  defaultProfile(&s->work);
  s->hist = hist;
  s->cap = cap;
  s->first = 0;
  s->count = 1;
  s->pos = 0;
  s->revision = 1;
  hist[0] = s->work;
  return Status::Ok;
}

Status sessionLoad(Session* s, const Profile& p) noexcept {
  if (s == nullptr) return Status::BadArgument;
  const Status v = validateProfile(p);
  if (v != Status::Ok) return v;
  s->work = p;
  s->first = 0;
  s->count = 1;
  s->pos = 0;
  s->hist[0] = s->work;
  ++s->revision;
  return Status::Ok;
}

Status sessionDo(Session* s, const Op& op) noexcept {
  if (s == nullptr) return Status::BadArgument;
  const Status st = apply(s->work, op, s->scratch);
  if (st != Status::Ok) return st;
  if (profilesEqual(s->work, snapC(s, s->pos))) return Status::Ok;
  s->count = uint16_t(s->pos + 1);                      // the redo entries go
  if (s->count == s->cap) {                             // the oldest goes
    s->first = uint16_t((s->first + 1u) % s->cap);
    --s->count;
  }
  s->hist[uint32_t(s->first + s->count) % s->cap] = s->work;
  ++s->count;
  s->pos = uint16_t(s->count - 1);
  ++s->revision;
  return Status::Ok;
}

bool sessionUndo(Session* s) noexcept {
  if (s == nullptr || s->pos == 0) return false;
  --s->pos;
  s->work = snap(s, s->pos);
  ++s->revision;
  return true;
}

bool sessionRedo(Session* s) noexcept {
  if (s == nullptr || s->pos + 1 >= s->count) return false;
  ++s->pos;
  s->work = snap(s, s->pos);
  ++s->revision;
  return true;
}

bool sessionCanUndo(const Session& s) noexcept { return s.pos > 0; }
bool sessionCanRedo(const Session& s) noexcept { return s.pos + 1 < s.count; }

}  // namespace sig::edit
