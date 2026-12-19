// sim/device/device.cpp - the simulated device (cycle 20 gate L4, plan 20 section 6.7). See device.h.
#include "device.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>

#include "app_core/Json.h"
#include "sysio.h"

namespace simdev {

namespace {

// ---- the simulated engine: tables are accepted, the clock is not simulated ------------------------------

const uint8_t kTabA[] = {1, 0, 1, 0};
const uint8_t kTabB[] = {1, 1, 0, 0, 1, 0};
const char* const kKeyA = "sim_a";
const char* const kKeyB = "sim_b";

app::PatternDesc builtinDesc(size_t i) {
  static const app::PatternDesc d[2] = {
      {&kTabA, kKeyA, app::EngineTable{kTabA, 4, 360}, 1, 0},
      {&kTabB, kKeyB, app::EngineTable{kTabB, 6, 720}, 3, 1}};
  return d[i];
}

}  // namespace

// The static callbacks, with access to the device's private members.
struct Device::Impl {
  static Device* D(void* c) { return static_cast<Device*>(c); }

  // ---- rec::FileOps: file 0 = the pack, file 1 = the compaction temporary; commitTemp is a rename ----
  static const char* fp(Device* d, int file) { return file == 0 ? d->path_.c_str() : d->tmp_.c_str(); }
  static bool fsize(void* c, int file, uint32_t* out) {
    bool missing = false;
    return sys::fileSize(fp(D(c), file), out, &missing);
  }
  static bool fread_(void* c, int file, uint32_t off, uint8_t* dst, uint32_t n) { return sys::readAt(fp(D(c), file), off, dst, n); }
  // The last failed append or sync, per device: true when it failed with ENOSPC (answers FileOps::noSpace).
  static std::map<const Device*, bool>& noSpaceMap() {
    static std::map<const Device*, bool> m;
    return m;
  }
  static bool fappend(void* c, int file, const uint8_t* src, uint32_t n) {
    errno = 0;
    const bool ok = sys::appendTo(fp(D(c), file), src, n);
    noSpaceMap()[D(c)] = !ok && errno == ENOSPC;
    return ok;
  }
  static bool fsync_(void* c, int file) {
    Device* d = D(c);
    if (d->fail_sync_ > 0 && --d->fail_sync_ == 0) { noSpaceMap()[d] = false; return false; }
    errno = 0;
    const bool ok = sys::syncFile(fp(d, file));
    noSpaceMap()[d] = !ok && errno == ENOSPC;
    return ok;
  }
  static bool fnospace(void* c) { return noSpaceMap()[D(c)]; }
  static bool ftrunc(void* c, int file, uint32_t size) { return sys::truncateFile(fp(D(c), file), size); }
  static bool fcommit(void* c) { return sys::renameFile(D(c)->tmp_.c_str(), D(c)->path_.c_str()); }
  static bool fremove(void* c) { sys::removeFile(D(c)->tmp_.c_str()); return true; }

  // ---- executor ports ----
  static app::EngErr eApply(void* c, const app::EngineTable& t, uint32_t) {
    (void)c;
    return t.slot_count == 0 ? app::EngErr::BadSlotCount : app::EngErr::Ok;
  }
  static app::EngErr eSetRpm(void* c, uint32_t rpm) { D(c)->eng_rpm_ = rpm; return app::EngErr::Ok; }
  static app::EngErr eStart(void* c) { D(c)->eng_run_ = true; return app::EngErr::Ok; }
  static app::EngErr eStop(void* c) { D(c)->eng_run_ = false; return app::EngErr::Ok; }
  static void eSetInv(void* c, uint8_t m) { D(c)->eng_inv_ = m; }
  static uint8_t eInv(void* c) { return D(c)->eng_inv_; }
  static bool eRunning(void* c) { return D(c)->eng_run_; }
  static bool eHealth(void*, uint32_t, app::Health*) { return false; }
  static bool eFreeze(void*) { return false; }
  static uint16_t eEdge(void*) { return 0; }
  static uint32_t eCycle(void*) { return 0; }

  static bool pBuiltin(void*, size_t i, app::PatternDesc* out) {
    if (i >= 2) return false;
    *out = builtinDesc(i);
    return true;
  }
  static bool pByKey(void*, const char* key, app::PatternDesc* out) {
    for (size_t i = 0; i < 2; ++i) {
      const app::PatternDesc d = builtinDesc(i);
      if (strcmp(d.key, key) == 0) { *out = d; return true; }
    }
    return false;
  }
  static void oState(void* c, const app::AppState& s) { D(c)->state_ = s; }
  static void oTable(void*, const app::TableInfo&, const uint8_t*) {}
  static void oRepublish(void*, const app::PatternDesc*, app::SavedShape*) {}
  static void oLoopback(void*, const char*) {}
  static void oFree(void*, const char* t) { free(const_cast<char*>(t)); }
  static char* oAlloc(void*, size_t n) { return static_cast<char*>(malloc(n)); }

  // ---- app::Host for dispatchJson: commands run on the spot (one thread) ----
  static bool hSubmit(void* c, const app::Command& cmd, bool) {
    Device* d = D(c);
    app::execCommand(&d->exec_, d->ports_, cmd, nullptr);
    return true;
  }
  static bool hCall(void* c, const app::Command& cmd, app::CallResult* out) {
    Device* d = D(c);
    out->status = app::CallStatus::Ok;
    out->text = nullptr;
    app::execCommand(&d->exec_, d->ports_, cmd, out);
    return true;
  }
  static void hRead(void* c, app::AppState* out) { *out = D(c)->state_; }
  static size_t hCount(void*) { return 2; }
  static const char* hResolve(void*, const char* key) {
    if (strcmp(key, kKeyA) == 0) return kKeyA;
    if (strcmp(key, kKeyB) == 0) return kKeyB;
    return nullptr;
  }
  static bool hLegacy(void*, size_t, app::PatternInfo*) { return false; }
  static void hEmit(void* c, const char* bytes, size_t n) {
    Device* d = D(c);
    if (d->cur_ != nullptr) (*d->cur_)(bytes, n);
  }
  static char* hAlloc(void*, size_t n) { return static_cast<char*>(malloc(n)); }
  static void hFree(void*, const char* p) { free(const_cast<char*>(p)); }

  // ---- linkp::Host ----
  static bool lCall(void* x, const app::Command& cmd, app::CallResult* res) {
    Device* d = static_cast<Conn*>(x)->dev;
    res->status = app::CallStatus::Ok;
    res->text = nullptr;
    app::execCommand(&d->exec_, d->ports_, cmd, res);
    return true;
  }
  static uint32_t lList(void* x, uint32_t from, rec::Row* rows, uint32_t max, uint32_t* total, uint32_t* gen) {
    Device* d = static_cast<Conn*>(x)->dev;
    const rec::Stats st = rec::stats(&d->ps_);
    *total = st.records;
    *gen = st.generation;
    return rec::list(&d->ps_, from, rows, max);
  }
  static bool lName(void* x, const char* key, char name[64]) {
    return rec::name(&static_cast<Conn*>(x)->dev->ps_, key, name) == rec::Err::Ok;
  }
  static void lStatus(void* x, app::ProfileStatus* st) { app_profile::status(&static_cast<Conn*>(x)->dev->prof_, st); }
  static void lLegacy(void* x, const char* line) {
    Conn* c = static_cast<Conn*>(x);
    c->dev->legacy(line, c->emit);
  }
  static void lHello2(void* x) {
    Conn* c = static_cast<Conn*>(x);
    const std::string l = c->dev->linkFrame() + "\n", t = c->dev->telFrame() + "\n";
    c->emit(l.data(), l.size());
    c->emit(t.data(), t.size());
  }
  static void lEmit(void* x, const char* bytes, size_t n) { static_cast<Conn*>(x)->emit(bytes, n); }
};

Device::Device(const Opts& o)
    : o_(o), idx_(o.records), cache_(o.records), entry_buf_(rec::kMaxEntryBytes), rec_scratch_(1300), ev_(o.events_max) {
  ps_ = rec::PackStore{};
  memset(&prof_, 0, sizeof prof_);
  memset(&state_, 0, sizeof state_);
  if (o_.store.empty()) {
    path_ = sys::makeTemp(getenv("TMPDIR"));
    own_file_ = true;
  } else {
    path_ = o_.store;
  }
  tmp_ = path_ + ".tmp";

  ports_ = app::ExecPorts{};
  ports_.engine = {this, Impl::eApply, Impl::eSetRpm, Impl::eStart, Impl::eStop, Impl::eSetInv, Impl::eInv,
                   Impl::eRunning, Impl::eHealth, Impl::eFreeze, Impl::eEdge, Impl::eCycle};
  ports_.clock = {this, [](void*) { return uint32_t(0); }, [](void*) { return uint32_t(0); }};
  ports_.patterns = {this, Impl::pBuiltin, Impl::pByKey};
  ports_.dsl = {this,
                [](void*, const char*, app::PatternDesc*) { return false; },
                [](void*) {},
                [](void*, app::PatternDesc*) {},
                [](void*) {},
                [](void*, const char*, const char*) { return false; },
                [](void*, const char*, char*, uint16_t) { return false; },
                [](void*, const char*) { return false; },
                nullptr, nullptr};
  ports_.capture = {this, [](void*) { return false; }, [](void*, uint16_t) { return true; },
                    [](void*, uint32_t) -> const char* { return nullptr; }};
  ports_.settings = {this,
                     [](void*, uint32_t) {},
                     [](void*, uint8_t) { return true; },
                     [](void*, const char*) { return true; },
                     [](void*, uint16_t, uint16_t, uint8_t, uint32_t) { return true; },
                     [](void*, const app::Settings&) {},
                     [](void*) {}};
  ports_.sweep = {this, [](void*, uint16_t, uint16_t, uint8_t, uint32_t) {}, [](void*, uint32_t) {}};
  ports_.owner = {this, Impl::oState, Impl::oTable, Impl::oRepublish, Impl::oLoopback, Impl::oFree, Impl::oAlloc};
  ports_.ui = {this,
               [](void*, uint32_t) {},
               [](void*, uint8_t) {},
               [](void*, bool) {},
               [](void*, bool) {},
               [](void*, uint8_t, uint8_t) {},
               [](void*, const char*) {},
               [](void*) {}};
  ports_.log = {this, [](void*, app::LogId, const app::LogArgs&) {}};
  ports_.diag = {this,
                 [](void*) { return uint32_t(0); },
                 [](void*) { return uint32_t(40000000); },
                 [](void*) { return int32_t(0); },
                 [](void*) { return int32_t(-1); },
                 [](void*) { return uint32_t(4096); }};

  memset(&dhost_, 0, sizeof dhost_);
  dhost_ = {this, Impl::hSubmit, Impl::hCall, Impl::hAlloc, Impl::hFree, Impl::hRead, Impl::hCount, Impl::hResolve,
            Impl::hLegacy, Impl::hEmit};

  verbs_ = "hello,list,rpm,start,stop,invert,selBuiltin,selNamed,sweep,capStart,capStop";
  memset(&caps_, 0, sizeof caps_);
  caps_.fw = "sim-1";
  caps_.board = "host_sim";
  caps_.ui_class = o_.ui;
  caps_.proto_min = 1;
  caps_.proto_max = o_.proto1 ? 1 : 2;
  caps_.store_records = o_.records;
  caps_.store_bytes = o_.max_bytes;
  caps_.list_page = 32;
  caps_.compile_page = 256;
  caps_.events_max = o_.events_max;
  caps_.dsl = false;
  caps_.store = true;
  caps_.play = true;
  caps_.phase = true;
  caps_.wifi = false;
  caps_.ws = true;
  caps_.player_table = false;
  caps_.player_slots_360 = 0;
  caps_.store_write_running = true;
  caps_.verbs = verbs_.c_str();

  openStore();
  resetExec();
}

Device::~Device() {
  if (own_file_) {
    sys::removeFile(path_.c_str());
    sys::removeFile(tmp_.c_str());
  }
}

void Device::openStore() {
  const rec::FileOps f = {this, Impl::fsize, Impl::fread_, Impl::fappend, Impl::fsync_, Impl::ftrunc, Impl::fcommit, Impl::fremove, Impl::fnospace};
  ps_ = rec::PackStore{};
  open_err_ = rec::open(&ps_, f, idx_.data(), uint32_t(idx_.size()), entry_buf_.data(), uint32_t(entry_buf_.size()), o_.max_bytes,
                        cache_.data(), uint32_t(cache_.size()));
  fprintf(stderr, "[store] open=%s records=%u\n", rec::errName(open_err_), unsigned(rec::stats(&ps_).records));
  app_profile::Config c;
  memset(&c, 0, sizeof c);
  c.store = &ps_;
  c.player.ctx = this;
  c.player.play = [](void*, const sig::Profile&, const sig::EdgeEvent*, size_t, uint16_t) { return app::ProfErr::None; };
  c.player.running = nullptr;                 // store_write_running: writes are allowed while the output runs
  c.player.slots_per_360 = 0;
  c.rec = rec_scratch_.data();
  c.rec_cap = uint16_t(rec_scratch_.size());
  c.ev = ev_.data();
  c.ev_cap = ev_.size();
  c.events_max = o_.events_max;
  app_profile::init(&prof_, c);
  ports_.profile = app_profile::makeOps(&prof_);
}

void Device::resetExec() {
  eng_run_ = false;
  eng_inv_ = 0;
  eng_rpm_ = 0;
  app::execInit(&exec_);
  app::Settings loaded;
  memset(&loaded, 0, sizeof loaded);
  loaded.rpm = 1000;
  app::execLoad(&exec_, ports_, loaded);      // no execBoot: the output does not start by itself
}

bool Device::load(const std::string& packFile, std::string* err) {
  sys::removeFile(tmp_.c_str());
  if (!sys::copyFile(packFile.c_str(), path_.c_str())) { *err = "cannot copy " + packFile; return false; }
  openStore();
  resetExec();
  return true;
}

bool Device::reset(std::string* err) {
  sys::removeFile(tmp_.c_str());
  if (!sys::emptyFile(path_.c_str())) { *err = "cannot empty the store"; return false; }
  fail_sync_ = 0;
  openStore();
  resetExec();
  return true;
}

bool Device::damage(std::string* err) {
  if (!sys::flipMiddleByte(path_.c_str(), err)) return false;
  openStore();
  resetExec();
  return true;
}

linkp::Host Device::host(Conn* c) {
  linkp::Host h;
  memset(&h, 0, sizeof h);
  h.ctx = c;
  h.emit = Impl::lEmit;
  h.call = Impl::lCall;
  h.list = Impl::lList;
  h.name = Impl::lName;
  h.status = Impl::lStatus;
  h.legacy = Impl::lLegacy;
  h.hello2 = Impl::lHello2;
  return h;
}

std::string Device::linkFrame() const {
  return "{\"t\":\"link\",\"mode\":\"STA\",\"ssid\":\"sim\",\"ip\":\"127.0.0.1\",\"rssi\":0,\"mdns\":\"siggen\"}";
}

std::string Device::telFrame() const {
  char b[320];
  snprintf(b, sizeof b,
           "{\"t\":\"tel\",\"rpm\":%u,\"baseRpm\":%u,\"run\":%s,\"pat\":\"%s\",\"deg\":%u,\"mask\":%u,\"inv\":%s,\"edge\":0,"
           "\"cycUs\":0,\"drop\":%u,\"stall\":%u}",
           unsigned(eng_run_ ? state_.base_rpm : 0), unsigned(state_.base_rpm ? state_.base_rpm : 1000), eng_run_ ? "true" : "false",
           state_.has_pattern ? state_.pattern_key : "", unsigned(state_.has_pattern ? state_.pattern_degrees : 360),
           unsigned(state_.has_pattern ? state_.channel_mask : 1), state_.inverted ? "true" : "false", unsigned(state_.drop_count),
           unsigned(state_.stall_count));
  return b;
}

void Device::catalog(const Emit& emit) const {
  static const char b[] = "{\"t\":\"catBegin\",\"n\":0}\n";
  static const char e[] = "{\"t\":\"catEnd\"}\n";
  emit(b, sizeof b - 1);
  emit(e, sizeof e - 1);
}

void Device::legacy(const char* line, const Emit& emit) {
  cur_ = &emit;
  const int32_t id = app::jsonGetId(line);
  auto unsupported = [&]() {
    std::string a = "{\"t\":\"ack\"";
    if (id >= 0) a += ",\"id\":" + std::to_string(id);
    a += ",\"ok\":false,\"err\":\"unsupported\"}\n";
    emit(a.data(), a.size());
  };
  if (app::jsonTypeIs(line, "hello")) {
    const std::string l = linkFrame() + "\n", t = telFrame() + "\n";
    emit(l.data(), l.size());
    emit(t.data(), t.size());
    catalog(emit);
  } else if (app::jsonTypeIs(line, "list")) {
    catalog(emit);
  } else if (app::jsonTypeIs(line, "scan") || app::jsonTypeIs(line, "provision") || app::jsonTypeIs(line, "forgetWifi") ||
             app::jsonTypeIs(line, "loadDsl") || app::jsonTypeIs(line, "save")) {
    unsupported();
  } else {
    app::dispatchJson(line, dhost_);
  }
  cur_ = nullptr;
}

}  // namespace simdev
