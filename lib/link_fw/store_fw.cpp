// lib/link_fw/store_fw.cpp - see store_fw.h.
//
// Verified against the vendored framework (arduino-esp32 3.3.13, ESP-IDF 5.5.6 prebuilt):
// heap_caps_calloc / heap_caps_free / MALLOC_CAP_SPIRAM (heap/include/esp_heap_caps.h:188, 113, 39);
// esp_timer_get_time (esp_timer/include/esp_timer.h:272); fs::FS::mountpoint, LittleFSFS::totalBytes,
// usedBytes (libraries/FS/src/FS.cpp:269, libraries/LittleFS/src/LittleFS.cpp:112-126, the figures of the
// boot line "[LittleFS] mounted: total=<t> used=<u>" of lib/storage/LittleFSInit.cpp).
#include "store_fw.h"

#include <new>
#include <stdio.h>
#include <string.h>

#include "GenLog.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "pack_file_lfs.h"

#if defined(SIGGEN_USE_LITTLEFS)
#include <LittleFS.h>
#endif

namespace link_fw {
namespace {

constexpr uint32_t kPsram = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
constexpr uint16_t kRecCap = 1248;   // >= sig::kMaxRecordBytes (1,247)

// Everything small that the store and the library keep, in one PSRAM block.
struct Ctx {
  PackFileLfs file;
  rec::PackStore store;
  app_profile::State prof;
  uint8_t rec[kRecCap];
  uint8_t entry[rec::kMaxEntryBytes];
  char dir[64];
};

// Static RAM of this module: these pointers and the flag. Written by setup() before the manager task
// exists (task creation orders the writes before the task's first read); read-only afterwards.
Ctx* s_ctx = nullptr;
rec::IndexEntry* s_idx = nullptr;
rec::RowCache* s_cache = nullptr;
sig::EdgeEvent* s_ev = nullptr;
bool s_on = false;
bool s_begun = false;

void releaseAll() {
  if (s_ctx != nullptr) {
    s_ctx->file.end();
    s_ctx->~Ctx();
    heap_caps_free(s_ctx);
  }
  heap_caps_free(s_idx);   // null is allowed
  heap_caps_free(s_cache);
  heap_caps_free(s_ev);
  s_ctx = nullptr;
  s_idx = nullptr;
  s_cache = nullptr;
  s_ev = nullptr;
}

bool off(ports::ILog* log, const char* reason) {
  releaseAll();
  s_on = false;
  genLog(log, "[store] off: %s\n", reason);
  return false;
}

uint32_t msSince(int64_t t0_us) { return uint32_t((esp_timer_get_time() - t0_us) / 1000); }

}  // namespace

bool storeFwBegin(const StoreFwConfig& cfg) {
  if (s_begun) return s_on;
  s_begun = true;
  ports::ILog* const log = cfg.log;

  // Room on the file system: the figures of the boot line, t - u >= 589,824 (plan 20.3.5).
  const char* mount = nullptr;
  uint32_t total = 0;
  uint32_t used = 0;
#if defined(SIGGEN_USE_LITTLEFS)
  mount = LittleFS.mountpoint();
  if (mount != nullptr) {
    total = uint32_t(LittleFS.totalBytes());
    used = uint32_t(LittleFS.usedBytes());
  }
#endif
  if (mount == nullptr || total < used || total - used < kMinFsFree) return off(log, "no space");

  // Every buffer from PSRAM.
  void* mem = heap_caps_calloc(1, sizeof(Ctx), kPsram);
  if (mem != nullptr) s_ctx = new (mem) Ctx();
  s_idx = static_cast<rec::IndexEntry*>(heap_caps_calloc(kStoreRecords, sizeof(rec::IndexEntry), kPsram));
  s_cache = static_cast<rec::RowCache*>(heap_caps_calloc(kStoreRecords, sizeof(rec::RowCache), kPsram));
  s_ev = static_cast<sig::EdgeEvent*>(heap_caps_calloc(kEventsMax, sizeof(sig::EdgeEvent), kPsram));
  if (s_ctx == nullptr || s_idx == nullptr || s_cache == nullptr || s_ev == nullptr) return off(log, "no psram");

  const int n = snprintf(s_ctx->dir, sizeof s_ctx->dir, "%s/lib", mount);
  if (n <= 0 || size_t(n) >= sizeof s_ctx->dir) return off(log, "no space");

  // The four file operations, shown on scratch files (assumption A-FW1).
  const Probe p = probe(s_ctx->dir);
  genLog(log, "[store] probe: append=%u sync=%u truncate=%u rename=%u\n", unsigned(p.append), unsigned(p.sync),
         unsigned(p.truncate), unsigned(p.rename));
  if (!p.append || !p.sync || !p.truncate || !p.rename) return off(log, "probe");
  if (!s_ctx->file.begin(s_ctx->dir)) return off(log, rec::errName(rec::Err::Io));

  // Open the pack: the index and the row cache are built here, so list and names read no file later.
  const int64_t t0 = esp_timer_get_time();
  const rec::Err e = rec::open(&s_ctx->store, fileOpsOf(&s_ctx->file), s_idx, kStoreRecords, s_ctx->entry,
                               uint32_t(sizeof s_ctx->entry), kStoreMaxBytes, s_cache, kStoreRecords);
  const uint32_t open_ms = msSince(t0);
  if (e != rec::Err::Ok) return off(log, rec::errName(e));

  app_profile::Config pc;
  memset(&pc, 0, sizeof pc);
  pc.store = &s_ctx->store;
  pc.player = cfg.player;
  pc.rec = s_ctx->rec;
  pc.rec_cap = kRecCap;
  pc.ev = s_ev;
  pc.ev_cap = kEventsMax;
  pc.events_max = kEventsMax;
  pc.tables[0] = cfg.tables[0];
  pc.tables[1] = cfg.tables[1];
  app_profile::init(&s_ctx->prof, pc);

  s_on = true;
  const rec::Stats st = rec::stats(&s_ctx->store);
  genLog(log, "[store] ok records=%u bytes=%u max=%u idx=%u open_ms=%u\n", unsigned(st.records),
         unsigned(st.file_bytes), unsigned(kStoreMaxBytes), unsigned(kStoreRecords), unsigned(open_ms));
  return true;
}

bool storeFwEnabled() { return s_on; }

void storeFwExec(app::CmdType type, app::ProfileCall* call) {
  if (call == nullptr) return;
  if (!s_on) {
    call->err = app::ProfErr::Unsupported;
    call->sig_status = 0;
    return;
  }
  app_profile::exec(&s_ctx->prof, type, call);
}

rec::PackStore* storeFwStore() { return s_on ? &s_ctx->store : nullptr; }

sig::EdgeEvent* storeFwEvents(size_t* cap) {
  if (cap != nullptr) *cap = s_on ? size_t(kEventsMax) : 0;
  return s_on ? s_ev : nullptr;
}

void storeFwStatus(app::ProfileStatus* out) {
  if (out == nullptr) return;
  if (!s_on) {
    memset(out, 0, sizeof *out);
    return;
  }
  app_profile::status(&s_ctx->prof, out);
}

}  // namespace link_fw
