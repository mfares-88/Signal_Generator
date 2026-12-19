// core/app_profile/AppProfile.cpp - see AppProfile.h.
#include "app_profile/AppProfile.h"

#include <string.h>

#include "sig_codec/Crc32.h"
#include "sig_codec/Record.h"
#include "sig_compile/Compile.h"
#include "sig_compile/Events.h"

namespace app_profile {
namespace {

using app::ProfErr;
using sig::Status;

ProfErr fromDecode(Status s) {
  if (s == Status::RecTooLong) return ProfErr::TooLarge;
  if (s == Status::BadKey) return ProfErr::BadKey;
  return ProfErr::BadRecord;
}

ProfErr fromStore(rec::Err e) {
  switch (e) {
    case rec::Err::Ok: return ProfErr::None;
    case rec::Err::NotFound: return ProfErr::NotFound;
    case rec::Err::BadRecord: return ProfErr::BadRecord;
    case rec::Err::BadKey: return ProfErr::BadKey;
    case rec::Err::TooLarge: return ProfErr::TooLarge;
    case rec::Err::Full: return ProfErr::StoreFull;
    case rec::Err::Io: return ProfErr::StoreIo;
    case rec::Err::Damaged: return ProfErr::StoreDamaged;
    case rec::Err::Version: return ProfErr::StoreDamaged;
    case rec::Err::BadArgs: return ProfErr::BadArgs;
  }
  return ProfErr::StoreIo;
}

uint32_t recordCrc(const uint8_t* r, size_t n) {   // the record's own CRC is its last four bytes
  return uint32_t(r[n - 4]) | (uint32_t(r[n - 3]) << 8) | (uint32_t(r[n - 2]) << 16) | (uint32_t(r[n - 1]) << 24);
}

// False when the table player's last table is no longer the active pattern.
bool stillActive(const State* st) { return st->cfg.player.active == nullptr || st->cfg.player.active(st->cfg.player.ctx); }

bool running(const State* st) { return st->cfg.player.running != nullptr && st->cfg.player.running(st->cfg.player.ctx); }

void fail(app::ProfileCall* c, ProfErr e, Status s = Status::Ok) {
  c->err = e;
  c->sig_status = uint8_t(s);
}

// A record into st->work. Sets the call's error and returns false on failure.
bool decodeInto(State* st, const uint8_t* r, size_t n, app::ProfileCall* c) {
  if (n > sig::kMaxRecordBytes) { fail(c, ProfErr::TooLarge, Status::RecTooLong); return false; }   // before the magic: a long text is "too large"
  const Status s = sig::decodeProfile(r, n, &st->work);
  if (s == Status::Ok) return true;
  fail(c, fromDecode(s), s);
  return false;
}

bool keyOk(const char* key, app::ProfileCall* c) {
  if (key == nullptr) { fail(c, ProfErr::BadArgs); return false; }
  const size_t n = strlen(key);
  if (sig::checkKeyBytes(reinterpret_cast<const uint8_t*>(key), n) != Status::Ok) {
    fail(c, ProfErr::BadKey, Status::BadKey);
    return false;
  }
  return true;
}

uint16_t slotsFor(const State* st, uint16_t cycle_deg) { return st->cfg.player.slots_per_360 != 0 ? cycle_deg : uint16_t(0); }

uint16_t qUnits(uint16_t slots) { return slots != 0 ? uint16_t(65536u / slots) : uint16_t(1); }

uint32_t eventsCrc(const sig::EdgeEvent* ev, size_t n) {
  uint32_t crc = 0;
  for (size_t i = 0; i < n; ++i) {
    const uint8_t b[4] = {uint8_t(ev[i].angle & 0xFFu), uint8_t(ev[i].angle >> 8), ev[i].state, 0};
    crc = sig::crc32(b, 4, crc);
  }
  return crc;
}

void phasesOf(const sig::Profile& p, uint16_t out[3]) {
  for (int i = 0; i < 3; ++i) out[i] = p.ch[i].enabled ? p.ch[i].phase : uint16_t(0);
}

// Compiles st->work, checks the player's raster, plays, and only then makes it the applied profile.
// `crc` is the record CRC the status will report. The call receives what plays now.
void playWork(State* st, app::ProfileCall* c, bool scratch, uint32_t crc) {
  const size_t cap = st->cfg.ev_cap < st->cfg.events_max ? st->cfg.ev_cap : size_t(st->cfg.events_max);
  sig::CompileInfo info;
  info.count = 0;
  info.cycle_deg = 0;
  const Status s = sig::compileProfile(st->work, sig::CompileOptions(), st->cfg.ev, cap, &info);
  if (s == Status::TooManyEvents) { fail(c, ProfErr::TooManyEvents, s); return; }
  if (s != Status::Ok) { fail(c, ProfErr::Compile, s); return; }
  const size_t n = info.count;
  if (st->cfg.player.slots_per_360 != 0 &&
      uint64_t(sig::minEventGap(st->cfg.ev, n)) * info.cycle_deg < 65536u) {
    fail(c, ProfErr::PlayerLimit);
    return;
  }
  const bool table = st->cfg.player.slots_per_360 != 0 && st->cfg.player.playTable != nullptr;
  if (table) {
    uint8_t* tab = st->cfg.tables[st->idle];
    if (tab == nullptr) { fail(c, ProfErr::Unsupported); return; }
    if (sig::eventsToTable(st->cfg.ev, n, info.cycle_deg, tab) != Status::Ok) { fail(c, ProfErr::Compile); return; }
    uint8_t mask = 0;
    for (int i = 0; i < 3; ++i) if (st->work.ch[i].enabled) mask = uint8_t(mask | (1u << i));
    // The player keeps the key until its next accepted table; st->work is overwritten by the next put.
    char* lent = st->lent_key[st->idle];
    memcpy(lent, st->work.key, sizeof st->lent_key[0]);
    const app::PlayTable pt = {lent, tab, info.cycle_deg, info.cycle_deg, mask};
    const ProfErr te = st->cfg.player.playTable(st->cfg.player.ctx, pt);
    if (te != ProfErr::None) { fail(c, te); return; }
    st->idle = uint8_t(st->idle ^ 1u);
  } else {
    if (st->cfg.player.play == nullptr) { fail(c, ProfErr::Unsupported); return; }
    const ProfErr pe = st->cfg.player.play(st->cfg.player.ctx, st->work, st->cfg.ev, n, info.cycle_deg);
    if (pe != ProfErr::None) { fail(c, pe); return; }
  }
  memcpy(&st->applied, &st->work, sizeof st->applied);
  st->has_applied = 1;
  st->scratch = scratch ? 1 : 0;
  st->crc = crc;
  st->ecrc = eventsCrc(st->cfg.ev, n);
  st->events = uint32_t(n);
  st->cycle_deg = info.cycle_deg;
  memcpy(st->key, st->applied.key, sizeof st->key);
  c->err = ProfErr::None;
  c->sig_status = 0;
  memcpy(c->out_key, st->key, sizeof c->out_key);
  c->crc = st->crc;
  c->ecrc = st->ecrc;
  c->events = st->events;
  c->cycle_deg = st->cycle_deg;
  phasesOf(st->applied, c->phase);
  c->slots = slotsFor(st, st->cycle_deg);
  c->q_units = qUnits(c->slots);
}

void doPut(State* st, app::ProfileCall* c) {
  if (c->rec == nullptr) { fail(c, ProfErr::BadArgs); return; }
  if (!decodeInto(st, c->rec, c->rec_len, c)) return;
  if (running(st)) { fail(c, ProfErr::Busy); return; }
  uint32_t crc = 0;
  const rec::Err e = rec::put(st->cfg.store, c->rec, c->rec_len, c->out_key, &crc);
  if (e != rec::Err::Ok) { fail(c, fromStore(e)); return; }
  c->err = ProfErr::None;
  c->crc = crc;
  c->out_len = c->rec_len;
  c->store_gen = rec::stats(st->cfg.store).generation;
}

void doGet(State* st, app::ProfileCall* c) {
  if (!keyOk(c->key, c)) return;
  if (c->dst == nullptr) { fail(c, ProfErr::BadArgs); return; }
  uint16_t n = 0;
  const rec::Err e = rec::get(st->cfg.store, c->key, c->dst, c->dst_cap, &n);
  if (e != rec::Err::Ok) { fail(c, fromStore(e)); return; }
  c->err = ProfErr::None;
  c->out_len = n;
  c->crc = recordCrc(c->dst, n);
  c->store_gen = rec::stats(st->cfg.store).generation;
}

void doDelete(State* st, app::ProfileCall* c) {
  if (!keyOk(c->key, c)) return;
  if (running(st)) { fail(c, ProfErr::Busy); return; }
  const rec::Err e = rec::del(st->cfg.store, c->key);
  if (e != rec::Err::Ok) { fail(c, fromStore(e)); return; }
  c->err = ProfErr::None;
  c->store_gen = rec::stats(st->cfg.store).generation;
}

void doApply(State* st, app::ProfileCall* c) {
  const bool has_rec = c->rec != nullptr;
  const bool has_key = c->key != nullptr;
  if (has_rec == has_key) { fail(c, ProfErr::BadArgs); return; }
  if (has_rec) {
    if (!decodeInto(st, c->rec, c->rec_len, c)) return;
    playWork(st, c, true, recordCrc(c->rec, c->rec_len));
    return;
  }
  if (!keyOk(c->key, c)) return;
  uint16_t n = 0;
  const rec::Err e = rec::get(st->cfg.store, c->key, st->cfg.rec, st->cfg.rec_cap, &n);
  if (e != rec::Err::Ok) { fail(c, fromStore(e)); return; }
  if (!decodeInto(st, st->cfg.rec, n, c)) return;
  playWork(st, c, false, recordCrc(st->cfg.rec, n));
}

void doPhase(State* st, app::ProfileCall* c) {
  if (c->channel > 2) { fail(c, ProfErr::BadArgs); return; }
  if (!st->has_applied || !stillActive(st)) { fail(c, ProfErr::NoProfile); return; }
  if (!st->applied.ch[c->channel].enabled) { fail(c, ProfErr::BadArgs); return; }
  memcpy(&st->work, &st->applied, sizeof st->work);
  st->work.ch[c->channel].phase = c->units;
  playWork(st, c, st->scratch != 0, st->crc);
}

}  // namespace

void init(State* st, const Config& cfg) {
  memset(st, 0, sizeof *st);
  st->cfg = cfg;
}

void exec(State* st, app::CmdType type, app::ProfileCall* call) {
  call->err = ProfErr::BadArgs;
  call->sig_status = 0;
  switch (type) {
    case app::CmdType::ProfilePut: doPut(st, call); break;
    case app::CmdType::ProfileGet: doGet(st, call); break;
    case app::CmdType::ProfileDelete: doDelete(st, call); break;
    case app::CmdType::ProfileApply: doApply(st, call); break;
    case app::CmdType::PhaseSet: doPhase(st, call); break;
    default: break;
  }
}

void status(const State* st, app::ProfileStatus* out) {
  memset(out, 0, sizeof *out);
  if (!st->has_applied || !stillActive(st)) return;
  out->applied = 1;
  out->scratch = st->scratch;
  memcpy(out->key, st->key, sizeof out->key);
  out->crc = st->crc;
  out->ecrc = st->ecrc;
  out->events = st->events;
  out->cycle_deg = st->cycle_deg;
  phasesOf(st->applied, out->phase);
  out->player = st->cfg.player.slots_per_360 != 0 ? 1 : 0;
  out->slots = slotsFor(st, st->cycle_deg);
  out->q_units = qUnits(out->slots);
}

app::ProfileOps makeOps(State* st) {
  app::ProfileOps o;
  o.ctx = st;
  o.exec = [](void* ctx, app::CmdType t, app::ProfileCall* c) { exec(static_cast<State*>(ctx), t, c); };
  return o;
}

}  // namespace app_profile
