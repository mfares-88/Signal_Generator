// rec_ram_file.h - a RAM rec::FileOps for the record-store tests (cycle 20, plan 20 section 6.4, M-1, M-2, m-6).
// A space limit, three programmable failures (append, sync, truncate at the n-th call), a failing
// commit, and a power-cut switch that keeps a prefix of the last append. Test code: heap allowed.
#pragma once
#include <stdint.h>
#include <string.h>

#include <string>
#include <vector>

#include "rec_store/PackStore.h"
#include "sig_codec/Record.h"
#include "sig_model/Profile.h"

namespace rectest {

struct RamFile {
  std::vector<uint8_t> f[2];
  uint32_t space_limit = 0xFFFFFFFFu;      // total bytes of both files
  // Calls since the last resetCounters(): a failure is programmed at the n-th call (1-based), 0 = never.
  int append_calls = 0, sync_calls = 0, truncate_calls = 0, commit_calls = 0;
  int fail_append_at = 0, fail_sync_at = 0, fail_truncate_at = 0;
  uint32_t fail_append_keep = 0;           // bytes of the failed append that reach the file
  uint64_t fail_read_at = 0;               // from the n-th read (counted by `reads`) on, every read fails; 0 = never
  bool fail_commit = false, fail_remove = false;
  bool commit_then_fail = false;           // commitTemp renames, then reports failure (a reopen that failed)
  bool die_after_commit = false;           // with commit_then_fail: every later call fails too
  bool report_space = false;               // bind FileOps::noSpace
  bool last_no_space = false;              // the last failed append hit space_limit
  // Power cut: mutating operation number `cut_at` (1-based, over append, sync, truncate, commit, remove)
  // does not complete. An append keeps `cut_keep` bytes. Every call after it fails.
  int mutating = 0, cut_at = 0;
  uint32_t cut_keep = 0;
  bool dead = false;
  uint64_t reads = 0, read_bytes = 0, writes = 0;   // writes: mutating operations that did something

  void resetCounters() {
    append_calls = sync_calls = truncate_calls = commit_calls = 0;
    fail_append_at = fail_sync_at = fail_truncate_at = 0;
    fail_append_keep = 0;
    fail_commit = fail_remove = false;
    fail_read_at = 0;
    commit_then_fail = die_after_commit = false;
    mutating = cut_at = 0;
    cut_keep = 0;
    reads = read_bytes = writes = 0;
  }
  uint32_t used() const { return uint32_t(f[0].size() + f[1].size()); }
  bool cutNow() {
    ++mutating;
    if (cut_at != 0 && mutating == cut_at) { dead = true; return true; }
    return false;
  }

  bool size(int file, uint32_t* out) {
    if (dead) return false;
    *out = uint32_t(f[file].size());
    return true;
  }
  bool readAt(int file, uint32_t off, uint8_t* dst, uint32_t n) {
    if (dead) return false;
    ++reads;
    if (fail_read_at != 0 && reads >= fail_read_at) return false;
    read_bytes += n;
    if (uint64_t(off) + n > f[file].size()) return false;
    if (n) memcpy(dst, f[file].data() + off, n);
    return true;
  }
  bool append(int file, const uint8_t* src, uint32_t n) {
    if (dead) return false;
    ++append_calls;
    if (cutNow()) {
      uint32_t keep = cut_keep < n ? cut_keep : n;
      f[file].insert(f[file].end(), src, src + keep);
      return false;
    }
    if (fail_append_at != 0 && append_calls == fail_append_at) {
      uint32_t keep = fail_append_keep < n ? fail_append_keep : n;
      f[file].insert(f[file].end(), src, src + keep);
      return false;
    }
    last_no_space = false;
    if (uint64_t(used()) + n > space_limit) { last_no_space = true; return false; }
    f[file].insert(f[file].end(), src, src + n);
    ++writes;
    return true;
  }
  bool sync(int file) {
    (void)file;
    if (dead) return false;
    ++sync_calls;
    if (cutNow()) return false;
    if (fail_sync_at != 0 && sync_calls == fail_sync_at) return false;
    return true;
  }
  bool truncate(int file, uint32_t size) {
    if (dead) return false;
    ++truncate_calls;
    if (cutNow()) return false;
    if (fail_truncate_at != 0 && truncate_calls == fail_truncate_at) return false;
    if (size > f[file].size()) return false;
    f[file].resize(size);
    ++writes;
    return true;
  }
  bool commitTemp() {
    if (dead) return false;
    ++commit_calls;
    if (cutNow()) return false;
    if (fail_commit) return false;
    f[0] = f[1];
    f[1].clear();
    ++writes;
    if (commit_then_fail) { if (die_after_commit) dead = true; return false; }
    return true;
  }
  bool removeTemp() {
    if (dead) return false;
    if (cutNow()) return false;
    if (fail_remove) return false;
    f[1].clear();
    return true;
  }

  rec::FileOps ops() {
    rec::FileOps o;
    o.ctx = this;
    o.size = [](void* c, int fl, uint32_t* out) { return static_cast<RamFile*>(c)->size(fl, out); };
    o.readAt = [](void* c, int fl, uint32_t off, uint8_t* d, uint32_t n) { return static_cast<RamFile*>(c)->readAt(fl, off, d, n); };
    o.append = [](void* c, int fl, const uint8_t* s, uint32_t n) { return static_cast<RamFile*>(c)->append(fl, s, n); };
    o.sync = [](void* c, int fl) { return static_cast<RamFile*>(c)->sync(fl); };
    o.truncate = [](void* c, int fl, uint32_t n) { return static_cast<RamFile*>(c)->truncate(fl, n); };
    o.commitTemp = [](void* c) { return static_cast<RamFile*>(c)->commitTemp(); };
    o.removeTemp = [](void* c) { return static_cast<RamFile*>(c)->removeTemp(); };
    if (report_space) o.noSpace = [](void* c) { return static_cast<RamFile*>(c)->last_no_space; };
    return o;
  }
};

// A store with its lent memory. cache_n = 0: no row cache.
struct Store {
  RamFile* file;
  std::vector<rec::IndexEntry> idx;
  std::vector<rec::RowCache> cache;
  std::vector<uint8_t> buf;
  rec::PackStore ps;
  rec::Err openErr = rec::Err::Ok;
  Store(RamFile* f, uint32_t idx_cap = 1000, uint32_t max_bytes = 262144, bool with_cache = false)
      : file(f), idx(idx_cap), cache(with_cache ? idx_cap : 0), buf(rec::kMaxEntryBytes) {
    memset(static_cast<void*>(&ps), 0, sizeof ps);
    openErr = rec::open(&ps, f->ops(), idx.data(), idx_cap, buf.data(), uint32_t(buf.size()), max_bytes,
                        with_cache ? cache.data() : nullptr, with_cache ? idx_cap : 0);
  }
};

// ---- records -------------------------------------------------------------------------------------

inline std::vector<uint8_t> encode(const sig::Profile& p) {
  std::vector<uint8_t> v(sig::kMaxRecordBytes);
  size_t n = 0;
  if (sig::encodeProfile(p, v.data(), v.size(), &n) != sig::Status::Ok) return {};
  v.resize(n);
  return v;
}

// A small valid record: a symmetric crank, `teeth` teeth.
inline std::vector<uint8_t> smallRec(const char* key, const char* name = "", uint16_t teeth = 4) {
  static sig::Profile p;
  memset(&p, 0, sizeof p);
  strncpy(p.key, key, 63);
  strncpy(p.name, name, 63);
  p.ch[0].enabled = true;
  p.ch[0].mode = sig::Mode::Symmetric;
  p.ch[0].teeth = teeth;
  p.ch[0].duty_num = 1;
  p.ch[0].duty_den = 2;
  return encode(p);
}

// The largest record, 1,247 bytes: a 63-byte key, 63-byte name and tags, three missing-tooth channels
// holding all 512 pool words. `serial` makes a distinct 63-byte key (a letter, then the number in 5 digits).
inline std::string bigKey(unsigned serial) {
  char k[64];
  memset(k, 'k', 63);
  k[0] = 'B';
  snprintf(k + 1, 8, "%05u", serial);
  memcpy(k + 6, "_____", 5);   // overwrites the NUL snprintf wrote, key stays 63 long
  k[63] = 0;
  return std::string(k, 63);
}
inline std::vector<uint8_t> bigRec(unsigned serial) {
  static sig::Profile p;
  memset(&p, 0, sizeof p);
  const std::string k = bigKey(serial);
  memcpy(p.key, k.data(), 63);
  memset(p.name, 'N', 63);
  memset(p.tags, 'T', 63);
  const int counts[3] = {170, 171, 171};
  size_t at = 0;
  for (int ch = 0; ch < 3; ++ch) {
    sig::Channel& c = p.ch[ch];
    c.enabled = true;
    c.mode = sig::Mode::Missing;
    c.teeth = uint16_t(counts[ch]);
    c.duty_num = 1;
    c.duty_den = 2;
    for (int k2 = 0; k2 < counts[ch]; ++k2)
      p.pool[at++] = sig::makeRun((k2 & 1) ? sig::RunType::Missing : sig::RunType::Teeth, 1);
    c.word_count = uint16_t(counts[ch]);
  }
  return encode(p);
}

inline uint32_t recCrc(const std::vector<uint8_t>& r) {
  const size_t n = r.size();
  return uint32_t(r[n - 4]) | (uint32_t(r[n - 3]) << 8) | (uint32_t(r[n - 2]) << 16) | (uint32_t(r[n - 1]) << 24);
}

inline std::string keyName(unsigned i) {   // "k000".."k999", sorts as it numbers
  char b[16];
  snprintf(b, sizeof b, "k%03u", i);
  return b;
}

// The whole live set through list(), as "key:len:crc" in order.
inline std::vector<std::string> dump(rec::PackStore* s) {
  std::vector<std::string> out;
  std::vector<rec::Row> rows(32);
  uint32_t from = 0;
  for (;;) {
    const uint32_t n = rec::list(s, from, rows.data(), 32);
    for (uint32_t i = 0; i < n; ++i) {
      char b[120];
      snprintf(b, sizeof b, "%s:%u:%08x", rows[i].key, unsigned(rows[i].rec_len), unsigned(rows[i].crc));
      out.push_back(b);
    }
    if (n < 32) break;
    from += n;
  }
  return out;
}

}  // namespace rectest
