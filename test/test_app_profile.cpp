// test_app_profile.cpp - core/app_profile (cycle 20 gate L3, plan 20 sections 6.3, 6.6, 20.3.6): the profile
// library behind app::ProfileOps over a rec::PackStore and a player callback.
// M34: a put accepted while the player reports running. M25: phase.set that adds instead of sets (A-L5).
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "app_core/ProfileCmd.h"
#include "app_profile/AppProfile.h"
#include "rec_ram_file.h"
#include "sig_codec/Crc32.h"
#include "sig_codec/Record.h"
#include "sig_compile/Compile.h"
#include "sig_compile/Events.h"
#include "sig_test_util.h"

using namespace rectest;
using app::CmdType;
using app::ProfErr;

namespace {

// The board's table player: records every PlayTable it is handed, with a copy of the raster.
struct FakeTable {
  int calls = 0;
  ProfErr result = ProfErr::None;
  bool active = true;
  app::PlayTable last{};
  std::vector<uint8_t> raster;
  std::vector<const uint8_t*> ptrs;
};
struct FakePlayer {
  FakeTable ft;
  int calls = 0;
  bool running = false;
  ProfErr result = ProfErr::None;
  std::vector<sig::EdgeEvent> last;
  uint16_t last_deg = 0;
  sig::Profile last_profile;
  uint16_t last_phase0 = 0;
};

ProfErr fakePlay(void* ctx, const sig::Profile& p, const sig::EdgeEvent* ev, size_t n, uint16_t deg) {
  FakePlayer* f = static_cast<FakePlayer*>(ctx);
  ++f->calls;
  if (f->result != ProfErr::None) return f->result;
  f->last.assign(ev, ev + n);
  f->last_deg = deg;
  f->last_profile = p;
  f->last_phase0 = p.ch[0].phase;
  return ProfErr::None;
}
bool fakeRunning(void* ctx) { return static_cast<FakePlayer*>(ctx)->running; }
ProfErr fakePlayTable(void* ctx, const app::PlayTable& t) {
  FakeTable* f = &static_cast<FakePlayer*>(ctx)->ft;
  ++f->calls;
  if (f->result != ProfErr::None) { f->ptrs.push_back(t.slots); return f->result; }
  f->last = t;
  f->raster.assign(t.slots, t.slots + t.slot_count);
  f->ptrs.push_back(t.slots);
  return ProfErr::None;
}
bool fakeTableActive(void* ctx) { return static_cast<FakePlayer*>(ctx)->ft.active; }


struct Rig {
  RamFile rf;
  Store store;
  FakePlayer fp;
  std::vector<uint8_t> scratch;
  std::vector<sig::EdgeEvent> ev;
  app_profile::State st;
  explicit Rig(uint16_t slots = 0, uint32_t events_max = 163840, size_t ev_cap = 163840)
      : store(&rf), scratch(1300), ev(ev_cap) {
    app_profile::Config c;
    memset(&c, 0, sizeof c);
    c.store = &store.ps;
    c.player.ctx = &fp;
    c.player.play = fakePlay;
    c.player.running = fakeRunning;
    c.player.slots_per_360 = slots;
    c.rec = scratch.data();
    c.rec_cap = uint16_t(scratch.size());
    c.ev = ev.data();
    c.ev_cap = ev.size();
    c.events_max = events_max;
    app_profile::init(&st, c);
  }
  uint8_t tabA[720], tabB[720];
  // The board configuration: 1-degree raster into two lent tables, handed to playTable.
  void useTablePlayer() {
    memset(tabA, 0xEE, sizeof tabA);
    memset(tabB, 0xEE, sizeof tabB);
    st.cfg.player.slots_per_360 = 360;
    st.cfg.player.playTable = fakePlayTable;
    st.cfg.player.active = fakeTableActive;
    st.cfg.tables[0] = tabA;
    st.cfg.tables[1] = tabB;
  }
  app::ProfileCall call(CmdType t, const std::vector<uint8_t>* rec, const char* key) {
    app::ProfileCall c;
    memset(&c, 0, sizeof c);
    if (rec) { c.rec = rec->empty() ? reinterpret_cast<const uint8_t*>("") : rec->data(); c.rec_len = uint16_t(rec->size()); }
    c.key = key;
    app_profile::exec(&st, t, &c);
    return c;
  }
  app::ProfileCall put(const std::vector<uint8_t>& r) { return call(CmdType::ProfilePut, &r, nullptr); }
  app::ProfileCall apply(const std::vector<uint8_t>& r) { return call(CmdType::ProfileApply, &r, nullptr); }
  app::ProfileCall applyKey(const char* k) { return call(CmdType::ProfileApply, nullptr, k); }
  app::ProfileCall del(const char* k) { return call(CmdType::ProfileDelete, nullptr, k); }
  app::ProfileCall phase(unsigned ch, unsigned units) {
    app::ProfileCall c;
    memset(&c, 0, sizeof c);
    c.channel = uint8_t(ch);
    c.units = uint16_t(units);
    app_profile::exec(&st, CmdType::PhaseSet, &c);
    return c;
  }
  app::ProfileStatus status() {
    app::ProfileStatus s;
    memset(&s, 0, sizeof s);
    app_profile::status(&st, &s);
    return s;
  }
};

std::vector<uint8_t> teethRec(const char* key, uint16_t teeth, uint16_t phase0 = 0, bool cam = false, uint16_t phase1 = 0) {
  sig::Profile p;
  memset(&p, 0, sizeof p);
  strncpy(p.key, key, 63);
  strncpy(p.name, key, 63);
  p.ch[0].enabled = true;
  p.ch[0].mode = sig::Mode::Symmetric;
  p.ch[0].teeth = teeth;
  p.ch[0].duty_num = 1;
  p.ch[0].duty_den = 2;
  p.ch[0].phase = phase0;
  if (cam) {
    p.ch[1].enabled = true;
    p.ch[1].mode = sig::Mode::Symmetric;
    p.ch[1].teeth = 2;
    p.ch[1].duty_num = 1;
    p.ch[1].duty_den = 2;
    p.ch[1].phase = phase1;
  }
  return encode(p);
}

// What the compiler says about a record, independently of app_profile: event count and the CRC of the
// event bytes (angle low, angle high, state, 0).
struct Expect { size_t n; uint16_t deg; uint32_t ecrc; };
Expect expectFor(const std::vector<uint8_t>& rec, int ph0 = -1, int ph1 = -1) {
  static sig::Profile p;
  CHECK(sig::decodeProfile(rec.data(), rec.size(), &p) == sig::Status::Ok);
  if (ph0 >= 0) p.ch[0].phase = uint16_t(ph0);
  if (ph1 >= 0) p.ch[1].phase = uint16_t(ph1);
  std::vector<sig::EdgeEvent> ev(20000);
  sig::CompileInfo info;
  info.count = 0;
  info.cycle_deg = 0;
  CHECK(sig::compileProfile(p, sig::CompileOptions(), ev.data(), ev.size(), &info) == sig::Status::Ok);
  uint32_t crc = 0;
  for (size_t i = 0; i < info.count; ++i) {
    const uint8_t b[4] = {uint8_t(ev[i].angle & 0xFF), uint8_t(ev[i].angle >> 8), ev[i].state, 0};
    crc = sig::crc32(b, 4, crc);
  }
  return {info.count, info.cycle_deg, crc};
}

void testPutGetDelete() {
  Rig r;
  const auto a = teethRec("alpha", 6);
  app::ProfileCall c = r.put(a);
  CHECK(c.err == ProfErr::None);
  CHECK(strcmp(c.out_key, "alpha") == 0);
  CHECK_EQ(c.crc, recCrc(a));
  CHECK_EQ(c.out_len, a.size());
  CHECK_EQ(c.store_gen, 1);
  CHECK_EQ(r.fp.calls, 0);                                   // a put plays nothing
  // replace under the same key
  const auto a2 = teethRec("alpha", 8);
  c = r.put(a2);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.store_gen, 2);
  CHECK_EQ(rec::stats(&r.store.ps).records, 1);
  // get
  std::vector<uint8_t> dst(1300);
  app::ProfileCall g;
  memset(&g, 0, sizeof g);
  g.key = "alpha";
  g.dst = dst.data();
  g.dst_cap = uint16_t(dst.size());
  app_profile::exec(&r.st, CmdType::ProfileGet, &g);
  CHECK(g.err == ProfErr::None);
  CHECK_EQ(g.out_len, a2.size());
  CHECK(memcmp(dst.data(), a2.data(), a2.size()) == 0);
  CHECK_EQ(g.crc, recCrc(a2));
  // get: missing, bad key, no key, buffer too small
  g.key = "nothing";
  app_profile::exec(&r.st, CmdType::ProfileGet, &g);
  CHECK(g.err == ProfErr::NotFound);
  g.key = "bad key!";
  app_profile::exec(&r.st, CmdType::ProfileGet, &g);
  CHECK(g.err == ProfErr::BadKey);
  CHECK_EQ(g.sig_status, uint8_t(sig::Status::BadKey));
  g.key = nullptr;
  app_profile::exec(&r.st, CmdType::ProfileGet, &g);
  CHECK(g.err == ProfErr::BadArgs);
  g.key = "alpha";
  g.dst_cap = 4;
  app_profile::exec(&r.st, CmdType::ProfileGet, &g);
  CHECK(g.err != ProfErr::None);
  // delete
  c = r.del("alpha");
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(rec::stats(&r.store.ps).records, 0);
  c = r.del("alpha");
  CHECK(c.err == ProfErr::NotFound);
  c = r.del("bad key");
  CHECK(c.err == ProfErr::BadKey);
  c = r.del(nullptr);
  CHECK(c.err == ProfErr::BadArgs);
}

void testPutValidation() {
  Rig r;
  auto good = teethRec("alpha", 6);
  auto bad = good;
  bad[bad.size() - 1] ^= 0x55;                                // CRC byte
  app::ProfileCall c = r.put(bad);
  CHECK(c.err == ProfErr::BadRecord);
  CHECK_EQ(c.sig_status, uint8_t(sig::Status::RecBadCrc));
  c = r.put(std::vector<uint8_t>());
  CHECK(c.err == ProfErr::BadRecord);
  CHECK_EQ(c.sig_status, uint8_t(sig::Status::RecTooShort));
  std::vector<uint8_t> big(1248, 0);
  c = r.put(big);
  CHECK(c.err == ProfErr::TooLarge);
  CHECK_EQ(c.sig_status, uint8_t(sig::Status::RecTooLong));
  CHECK_EQ(rec::stats(&r.store.ps).records, 0);              // nothing reached the store
  CHECK_EQ(rec::stats(&r.store.ps).generation, 0);
  // a record whose key is not a key
  sig::Profile p;
  memset(&p, 0, sizeof p);
  p.key[0] = 'a';
  p.key[1] = ' ';
  p.ch[0].enabled = true;
  p.ch[0].mode = sig::Mode::Symmetric;
  p.ch[0].teeth = 4;
  p.ch[0].duty_num = 1;
  p.ch[0].duty_den = 2;
  size_t n = 0;
  std::vector<uint8_t> raw(1300);
  const sig::Status s = sig::encodeProfile(p, raw.data(), raw.size(), &n);
  if (s == sig::Status::Ok) {                                 // the encoder may refuse it already
    raw.resize(n);
    c = r.put(raw);
    CHECK(c.err == ProfErr::BadKey);
  }
}

void testStoreErrorsAreMapped() {
  {   // the file would pass max_bytes: the store answers Full, which is STORE_FULL
    Rig r;
    r.store.ps.max_bytes = 16 + 40;
    app::ProfileCall c = r.put(teethRec("alpha", 6));
    CHECK(c.err == ProfErr::StoreFull);
    CHECK_EQ(rec::stats(&r.store.ps).records, 0);
    CHECK_EQ(c.store_gen, 0);
  }
  {   // a failed sync
    Rig r;
    r.rf.resetCounters();
    r.rf.fail_sync_at = 1;
    app::ProfileCall c = r.put(teethRec("alpha", 6));
    CHECK(c.err == ProfErr::StoreIo);
    CHECK_EQ(rec::stats(&r.store.ps).records, 0);
  }
}

void testBusyWhileRunning() {   // D-L22, M34
  Rig r;
  CHECK(r.put(teethRec("alpha", 6)).err == ProfErr::None);
  const uint32_t gen = rec::stats(&r.store.ps).generation;
  r.fp.running = true;
  app::ProfileCall c = r.put(teethRec("beta", 6));
  CHECK(c.err == ProfErr::Busy);
  CHECK_EQ(rec::stats(&r.store.ps).records, 1);              // M34: the record must not have been stored
  CHECK_EQ(rec::stats(&r.store.ps).generation, gen);
  c = r.del("alpha");
  CHECK(c.err == ProfErr::Busy);
  CHECK_EQ(rec::stats(&r.store.ps).records, 1);
  // a bad record is still reported as bad, not as busy
  auto bad = teethRec("gamma", 6);
  bad[bad.size() - 1] ^= 1;
  CHECK(r.put(bad).err == ProfErr::BadRecord);
  // reads and the scratch apply work while the output runs
  std::vector<uint8_t> dst(1300);
  app::ProfileCall g;
  memset(&g, 0, sizeof g);
  g.key = "alpha";
  g.dst = dst.data();
  g.dst_cap = uint16_t(dst.size());
  app_profile::exec(&r.st, CmdType::ProfileGet, &g);
  CHECK(g.err == ProfErr::None);
  CHECK(r.apply(teethRec("scratch", 4)).err == ProfErr::None);
  CHECK(r.applyKey("alpha").err == ProfErr::None);
  // stopped: the same put goes through
  r.fp.running = false;
  CHECK(r.put(teethRec("beta", 6)).err == ProfErr::None);
  CHECK(r.del("alpha").err == ProfErr::None);
}

void testApplyScratchAndStored() {
  Rig r;
  app::ProfileStatus s = r.status();
  CHECK_EQ(s.applied, 0);
  const auto a = teethRec("alpha", 6);
  const Expect ea = expectFor(a);
  app::ProfileCall c = r.apply(a);
  CHECK(c.err == ProfErr::None);
  CHECK(strcmp(c.out_key, "alpha") == 0);
  CHECK_EQ(c.crc, recCrc(a));
  CHECK_EQ(c.ecrc, ea.ecrc);
  CHECK_EQ(c.events, ea.n);
  CHECK_EQ(c.cycle_deg, ea.deg);
  CHECK_EQ(c.phase[0], 0);
  CHECK_EQ(c.slots, 0);
  CHECK_EQ(c.q_units, 1);
  CHECK_EQ(rec::stats(&r.store.ps).records, 0);              // scratch stores nothing
  CHECK_EQ(r.fp.calls, 1);
  CHECK_EQ(r.fp.last.size(), ea.n);
  CHECK_EQ(r.fp.last_deg, ea.deg);
  s = r.status();
  CHECK_EQ(s.applied, 1);
  CHECK_EQ(s.scratch, 1);
  CHECK(strcmp(s.key, "alpha") == 0);
  CHECK_EQ(s.crc, recCrc(a));
  CHECK_EQ(s.ecrc, ea.ecrc);
  CHECK_EQ(s.events, ea.n);
  CHECK_EQ(s.player, 0);
  CHECK_EQ(s.q_units, 1);
  // stored apply
  const auto b = teethRec("beta", 9, 0x1234, true, 0x4000);
  const Expect eb = expectFor(b);
  CHECK(r.put(b).err == ProfErr::None);
  c = r.applyKey("beta");
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.ecrc, eb.ecrc);
  CHECK_EQ(c.cycle_deg, 720);
  CHECK_EQ(c.phase[0], 0x1234);                              // the applied profile starts with the phases of its record
  CHECK_EQ(c.phase[1], 0x4000);
  CHECK_EQ(c.phase[2], 0);
  s = r.status();
  CHECK_EQ(s.scratch, 0);
  CHECK(strcmp(s.key, "beta") == 0);
  CHECK_EQ(s.phase[0], 0x1234);
  // errors leave the applied profile alone
  const int calls = r.fp.calls;
  CHECK(r.applyKey("nothing").err == ProfErr::NotFound);
  CHECK(r.applyKey("bad key").err == ProfErr::BadKey);
  app::ProfileCall both;
  memset(&both, 0, sizeof both);
  both.rec = a.data();
  both.rec_len = uint16_t(a.size());
  both.key = "beta";
  app_profile::exec(&r.st, CmdType::ProfileApply, &both);
  CHECK(both.err == ProfErr::BadArgs);
  app::ProfileCall none;
  memset(&none, 0, sizeof none);
  app_profile::exec(&r.st, CmdType::ProfileApply, &none);
  CHECK(none.err == ProfErr::BadArgs);
  auto bad = a;
  bad[3] ^= 0x40;
  CHECK(r.apply(bad).err == ProfErr::BadRecord);
  CHECK_EQ(r.fp.calls, calls);
  s = r.status();
  CHECK(strcmp(s.key, "beta") == 0);
}

void testReplacingOrDeletingTheStoredRecordDoesNotChangeTheOutput() {
  Rig r;
  const auto a = teethRec("alpha", 6);
  CHECK(r.put(a).err == ProfErr::None);
  CHECK(r.applyKey("alpha").err == ProfErr::None);
  const int calls = r.fp.calls;
  CHECK(r.put(teethRec("alpha", 12)).err == ProfErr::None);
  CHECK(r.del("alpha").err == ProfErr::None);
  CHECK_EQ(r.fp.calls, calls);
  const app::ProfileStatus s = r.status();
  CHECK_EQ(s.applied, 1);
  CHECK_EQ(s.crc, recCrc(a));                                // the applied copy, not the store's
  CHECK_EQ(s.ecrc, expectFor(a).ecrc);
}

void testApplyFailuresKeepThePreviousProfile() {
  Rig r(0, 100, 4096);                                        // events_max 100
  const auto small = teethRec("small", 6);
  CHECK(r.apply(small).err == ProfErr::None);
  const app::ProfileStatus before = r.status();
  const int calls = r.fp.calls;
  // too many events: 60 teeth = 120 edges
  app::ProfileCall c = r.apply(teethRec("many", 60));
  CHECK(c.err == ProfErr::TooManyEvents);
  CHECK_EQ(r.fp.calls, calls);
  app::ProfileStatus s = r.status();
  CHECK(strcmp(s.key, "small") == 0 && s.ecrc == before.ecrc && s.events == before.events);
  // exactly events_max is accepted (12 teeth = 24 edges here; use 50 teeth = 100 edges)
  c = r.apply(teethRec("edge100", 50));
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.events, 100);
  CHECK(r.apply(teethRec("edge102", 51)).err == ProfErr::TooManyEvents);
  // the player refuses: its error is passed on and nothing changes
  const app::ProfileStatus mid = r.status();
  r.fp.result = ProfErr::PeriodTooShort;
  c = r.apply(small);
  CHECK(c.err == ProfErr::PeriodTooShort);
  r.fp.result = ProfErr::None;
  s = r.status();
  CHECK(strcmp(s.key, mid.key) == 0 && s.ecrc == mid.ecrc);
  // the buffer is smaller than events_max: still TooManyEvents, not a crash
  Rig r2(0, 1000, 10);
  CHECK(r2.apply(teethRec("many", 60)).err == ProfErr::TooManyEvents);
}

void testTablePlayerFields() {
  Rig r(360);
  const auto a = teethRec("alpha", 6);
  app::ProfileCall c = r.apply(a);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.slots, 360);
  CHECK_EQ(c.q_units, 182);                                   // floor(65536 / 360)
  CHECK_EQ(r.status().player, 1);
  CHECK_EQ(r.status().slots, 360);
  const auto cam = teethRec("withcam", 6, 0, true);
  c = r.apply(cam);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.slots, 720);
  CHECK_EQ(c.q_units, 91);                                    // floor(65536 / 720)
  // two edges closer than one 1-degree slot: PLAYER_LIMIT before anything changes
  const int calls = r.fp.calls;
  c = r.apply(teethRec("dense", 400));
  CHECK(c.err == ProfErr::PlayerLimit);
  CHECK_EQ(r.fp.calls, calls);
  CHECK(strcmp(r.status().key, "withcam") == 0);
  // the events player takes the same profile
  Rig e(0);
  CHECK(e.apply(teethRec("dense", 400)).err == ProfErr::None);
  CHECK_EQ(e.status().player, 0);
}

// What the compiler and the rasteriser say about a record, independently of app_profile.
std::vector<uint8_t> rasterFor(const std::vector<uint8_t>& rec, uint16_t* deg) {
  static sig::Profile p;
  CHECK(sig::decodeProfile(rec.data(), rec.size(), &p) == sig::Status::Ok);
  std::vector<sig::EdgeEvent> ev(20000);
  sig::CompileInfo info;
  info.count = 0;
  info.cycle_deg = 0;
  CHECK(sig::compileProfile(p, sig::CompileOptions(), ev.data(), ev.size(), &info) == sig::Status::Ok);
  std::vector<uint8_t> t(info.cycle_deg);
  CHECK(sig::eventsToTable(ev.data(), info.count, info.cycle_deg, t.data()) == sig::Status::Ok);
  *deg = info.cycle_deg;
  return t;
}

void testTableHandedToThePlayer() {
  Rig r;
  r.useTablePlayer();
  const auto a = teethRec("alpha", 6);
  uint16_t deg = 0;
  const std::vector<uint8_t> want = rasterFor(a, &deg);
  app::ProfileCall c = r.apply(a);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(r.fp.ft.calls, 1);
  CHECK_EQ(r.fp.calls, 0);                                    // the events entry is not used on the table player
  CHECK(r.fp.ft.last.slots == r.tabA);                           // the first apply rasters into table 0
  CHECK_EQ(r.fp.ft.last.slot_count, 360);
  CHECK_EQ(r.fp.ft.last.degrees, 360);
  CHECK_EQ(r.fp.ft.last.channel_mask, 0x01);
  CHECK(strcmp(r.fp.ft.last.key, "alpha") == 0);
  CHECK(r.fp.ft.raster == want);                                 // 1-degree raster of the compiled events
  CHECK_EQ(c.slots, 360);
  // the second apply goes to the idle table; the table that plays is not touched
  const auto b = teethRec("beta", 10);
  const std::vector<uint8_t> wantB = rasterFor(b, &deg);
  const std::vector<uint8_t> firstCopy = r.fp.ft.raster;
  CHECK(r.apply(b).err == ProfErr::None);
  CHECK(r.fp.ft.last.slots == r.tabB);
  CHECK(memcmp(r.tabA, firstCopy.data(), 360) == 0);
  CHECK(r.fp.ft.raster == wantB);
  CHECK(r.apply(a).err == ProfErr::None);                     // and back
  CHECK(r.fp.ft.last.slots == r.tabA);
  // a profile with a camshaft: 720 slots, mask of the enabled channels
  CHECK(r.apply(teethRec("withcam", 6, 0, true)).err == ProfErr::None);
  CHECK_EQ(r.fp.ft.last.slot_count, 720);
  CHECK_EQ(r.fp.ft.last.degrees, 720);
  CHECK_EQ(r.fp.ft.last.channel_mask, 0x03);
}

void testTablePlayerRefusalKeepsTheTable() {
  Rig r;
  r.useTablePlayer();
  const auto a = teethRec("alpha", 6), b = teethRec("beta", 10);
  CHECK(r.apply(a).err == ProfErr::None);
  r.fp.ft.result = ProfErr::PeriodTooShort;                      // the engine's own refusal is passed on
  app::ProfileCall c = r.apply(b);
  CHECK(c.err == ProfErr::PeriodTooShort);
  CHECK(strcmp(r.status().key, "alpha") == 0);
  r.fp.ft.result = ProfErr::None;
  CHECK(r.apply(b).err == ProfErr::None);
  CHECK(r.fp.ft.ptrs.size() == 3 && r.fp.ft.ptrs[1] == r.fp.ft.ptrs[2]);   // the refused raster did not swap: the idle table is reused
  CHECK(r.fp.ft.last.slots == r.tabB);
  // two edges closer than one slot: PLAYER_LIMIT, the table player is not called
  const int calls = r.fp.ft.calls;
  CHECK(r.apply(teethRec("dense", 400)).err == ProfErr::PlayerLimit);
  CHECK_EQ(r.fp.ft.calls, calls);
  // no table lent: Unsupported before anything is rastered
  Rig n;
  n.useTablePlayer();
  n.st.cfg.tables[0] = nullptr;   // the idle table (index 0 at first) is missing
  CHECK(n.apply(a).err == ProfErr::Unsupported);
  CHECK_EQ(n.fp.ft.calls, 0);
}

void testLentKeyOutlivesWork() {   // Executor.h: PlayTable::key stays valid until the next execPlayTable
  Rig r;
  r.useTablePlayer();
  const auto a = teethRec("alpha", 6), b = teethRec("beta", 10);
  CHECK(r.put(a).err == ProfErr::None);
  CHECK(r.applyKey("alpha").err == ProfErr::None);
  const char* lent = r.fp.ft.last.key;                           // what the player holds
  CHECK(strcmp(lent, "alpha") == 0);
  CHECK(r.put(b).err == ProfErr::None);                          // decodes into st.work
  CHECK(strcmp(lent, "alpha") == 0);
  r.fp.ft.result = ProfErr::PeriodTooShort;                      // the engine refuses beta
  CHECK(r.apply(b).err == ProfErr::PeriodTooShort);
  CHECK(strcmp(lent, "alpha") == 0);
  CHECK(strcmp(r.fp.ft.last.key, "alpha") == 0);
  r.fp.ft.result = ProfErr::None;                                // an accepted apply swaps to a different buffer
  CHECK(r.apply(b).err == ProfErr::None);
  const char* lent2 = r.fp.ft.last.key;
  CHECK(strcmp(lent2, "beta") == 0);
  CHECK(r.put(a).err == ProfErr::None);
  CHECK(strcmp(lent2, "beta") == 0);
}

void testStatusFollowsTheActivePattern() {
  Rig r;
  r.useTablePlayer();
  CHECK(r.apply(teethRec("alpha", 6)).err == ProfErr::None);
  CHECK_EQ(r.status().applied, 1);
  r.fp.ft.active = false;                                        // another pattern was selected: nothing is applied now
  const app::ProfileStatus s = r.status();
  CHECK_EQ(s.applied, 0);
  CHECK(r.phase(0, 10).err == ProfErr::NoProfile);
  r.fp.ft.active = true;
  CHECK_EQ(r.status().applied, 1);
  CHECK(r.phase(0, 10).err == ProfErr::None);
}

void testPhaseSet() {
  Rig r;
  app::ProfileCall c = r.phase(0, 100);
  CHECK(c.err == ProfErr::NoProfile);
  const auto a = teethRec("alpha", 6, 0, true, 0);
  CHECK(r.apply(a).err == ProfErr::None);
  const Expect base = expectFor(a);
  c = r.phase(3, 0);
  CHECK(c.err == ProfErr::BadArgs);
  c = r.phase(2, 100);                                        // channel 2 is not enabled
  CHECK(c.err == ProfErr::BadArgs);
  // absolute: the same request twice gives the same state (M25)
  const Expect e1000 = expectFor(a, 1000);
  c = r.phase(0, 1000);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.ecrc, e1000.ecrc);
  CHECK_EQ(c.events, e1000.n);
  CHECK_EQ(c.phase[0], 1000);
  CHECK(c.ecrc != base.ecrc);
  const int calls = r.fp.calls;
  c = r.phase(0, 1000);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.ecrc, e1000.ecrc);
  CHECK_EQ(c.phase[0], 1000);
  CHECK_EQ(r.fp.calls, calls + 1);
  CHECK_EQ(r.fp.last_phase0, 1000);
  CHECK_EQ(r.fp.last.size(), e1000.n);
  // another channel, wrap value, back to the start
  c = r.phase(1, 65535);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(c.phase[1], 65535);
  CHECK_EQ(c.phase[0], 1000);
  const Expect e2 = expectFor(a, 1000, 65535);
  CHECK_EQ(c.ecrc, e2.ecrc);
  CHECK(e2.ecrc != e1000.ecrc);
  c = r.phase(0, 0);
  c = r.phase(1, 0);
  CHECK_EQ(c.ecrc, base.ecrc);
  // read-back through status
  c = r.phase(0, 4242);
  const app::ProfileStatus s = r.status();
  CHECK_EQ(s.phase[0], 4242);
  CHECK_EQ(s.ecrc, c.ecrc);
  CHECK_EQ(s.events, c.events);
  // the player refuses: the phase does not change
  r.fp.result = ProfErr::PeriodTooShort;
  c = r.phase(0, 7);
  CHECK(c.err == ProfErr::PeriodTooShort);
  r.fp.result = ProfErr::None;
  CHECK_EQ(r.status().phase[0], 4242);
  // a new apply starts from the phases in its record again
  CHECK(r.apply(a).err == ProfErr::None);
  CHECK_EQ(r.status().phase[0], 0);
}

void testOpsThunk() {
  Rig r;
  app::ProfileOps ops = app_profile::makeOps(&r.st);
  CHECK(ops.exec != nullptr);
  const auto a = teethRec("alpha", 6);
  app::ProfileCall c;
  memset(&c, 0, sizeof c);
  c.rec = a.data();
  c.rec_len = uint16_t(a.size());
  ops.exec(ops.ctx, CmdType::ProfilePut, &c);
  CHECK(c.err == ProfErr::None);
  CHECK_EQ(rec::stats(&r.store.ps).records, 1);
  // a command that is not a profile command is not this module's: BadArgs, nothing happens
  app::ProfileCall x;
  memset(&x, 0, sizeof x);
  ops.exec(ops.ctx, CmdType::Start, &x);
  CHECK(x.err == ProfErr::BadArgs);
}

}  // namespace

int main() {
  testPutGetDelete();
  testPutValidation();
  testStoreErrorsAreMapped();
  testBusyWhileRunning();
  testApplyScratchAndStored();
  testReplacingOrDeletingTheStoredRecordDoesNotChangeTheOutput();
  testApplyFailuresKeepThePreviousProfile();
  testTablePlayerFields();
  testTableHandedToThePlayer();
  testTablePlayerRefusalKeepsTheTable();
  testLentKeyOutlivesWork();
  testStatusFollowsTheActivePattern();
  testPhaseSet();
  testOpsThunk();
  return sigtest::finish("test_app_profile");
}
