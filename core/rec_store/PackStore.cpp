// core/rec_store/PackStore.cpp - the append-only pack store (cycle 20, plan 20 sections 6.4 and 21.5).
// Rules: contracts/profile_store/README.md. No allocation, no static state, no framework.
#include "rec_store/PackStore.h"

#include <string.h>

#include "sig_codec/Crc32.h"
#include "sig_codec/Record.h"

namespace rec {

Err openScan(PackStore* s);   // the file-reading part of open(), below

namespace {

enum : uint8_t { kBlocked = 1 };   // PackStore::mode: the header and every entry are unusable until compact()
enum : uint8_t { kVersion = 2 };   // a newer file: nothing is read or written
enum : uint8_t { kFailed = 3 };    // the index no longer describes the file (a commit that could not be reopened)

constexpr uint16_t kSync = 0xA5C3;
constexpr uint8_t kKindRecord = 1, kKindTomb = 2;
constexpr uint16_t kVersionNow = 1;

uint32_t pad4(uint32_t n) { return (n + 3u) & ~3u; }
uint32_t entryBytes(uint32_t key_len, uint32_t rec_len) { return kEntryHeaderBytes + pad4(key_len + rec_len); }

void put16(uint8_t* o, uint16_t v) {
  o[0] = uint8_t(v);
  o[1] = uint8_t(v >> 8);
}
void put32(uint8_t* o, uint32_t v) {
  for (int i = 0; i < 4; ++i) o[i] = uint8_t(v >> (8 * i));
}
uint16_t get16(const uint8_t* b) { return uint16_t(b[0] | (b[1] << 8)); }
uint32_t get32(const uint8_t* b) {
  return uint32_t(b[0]) | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
}

void makeHeader(uint8_t* h, uint32_t base_seq) {
  memcpy(h, "SGPK", 4);
  put16(h + 4, kVersionNow);
  put16(h + 6, uint16_t(kHeaderBytes));
  put32(h + 8, base_seq);
  put32(h + 12, sig::crc32(h, 12));
}

bool headerValid(const uint8_t* h) {
  return memcmp(h, "SGPK", 4) == 0 && get16(h + 6) == kHeaderBytes && sig::crc32(h, 12) == get32(h + 12);
}

// The entry in e (header, then body) gets its CRC. The body is key_len + rec_len bytes after the header.
uint32_t entryCrc(const uint8_t* e, uint32_t body_len) { return sig::crc32(e + kEntryHeaderBytes, body_len, sig::crc32(e, 12)); }

// Builds header and body in s->buf, seq = last_seq + 1. Returns the entry length (padded). Few parameters on
// purpose: a call with more than six pushes arguments, which makes the stack use of the caller dynamic (check P10).
uint32_t buildEntry(PackStore* s, uint8_t kind, const char* key, uint32_t key_len, const uint8_t* rec, uint32_t rec_len) {
  uint8_t* e = s->buf;
  put16(e, kSync);
  e[2] = kind;
  e[3] = uint8_t(key_len);
  put16(e + 4, uint16_t(rec_len));
  put16(e + 6, 0);
  put32(e + 8, s->last_seq + 1);
  memcpy(e + kEntryHeaderBytes, key, key_len);
  if (rec_len) memcpy(e + kEntryHeaderBytes + key_len, rec, rec_len);
  const uint32_t body = key_len + rec_len, total = entryBytes(key_len, rec_len);
  memset(e + kEntryHeaderBytes + body, 0, total - kEntryHeaderBytes - body);
  put32(e + 12, entryCrc(e, body));
  return total;
}

bool keyBytesOk(const char* key, uint32_t* len) {
  uint32_t n = 0;
  while (n < 64 && key[n] != '\0') ++n;
  if (n > kMaxKeyBytes) return false;
  if (sig::checkKeyBytes(reinterpret_cast<const uint8_t*>(key), n) != sig::Status::Ok) return false;
  *len = n;
  return true;
}

// Compares the key of index slot i with `key`. false: a file read failed.
bool slotKey(PackStore* s, uint32_t i, char have[64]) {
  if (s->cache) {
    memcpy(have, s->cache[i].key, 64);
  } else {
    const IndexEntry& x = s->idx[i];
    if (!s->f.readAt(s->f.ctx, 0, x.off + kEntryHeaderBytes, reinterpret_cast<uint8_t*>(have), x.key_len)) return false;
    have[x.key_len] = '\0';
  }
  return true;
}

bool compareSlot(PackStore* s, uint32_t i, const char* key, int* out) {
  char have[64];
  if (!slotKey(s, i, have)) return false;
  *out = strcmp(have, key);
  return true;
}

void swapSlots(PackStore* s, uint32_t a, uint32_t b) {
  const IndexEntry t = s->idx[a];
  s->idx[a] = s->idx[b];
  s->idx[b] = t;
  if (s->cache) {
    const RowCache c = s->cache[a];
    s->cache[a] = s->cache[b];
    s->cache[b] = c;
  }
}

// Heap sort of the index (and the cache) by key bytes: open() fills the index in file order and sorts once,
// instead of shifting every row for each key that arrives out of order. false: a file read failed.
bool siftDown(PackStore* s, uint32_t root, uint32_t n) {
  char a[64], b[64];
  for (;;) {
    uint32_t big = root;
    const uint32_t l = 2 * root + 1, r = l + 1;
    if (l < n) {
      if (!slotKey(s, big, a) || !slotKey(s, l, b)) return false;
      if (strcmp(a, b) < 0) big = l;
    }
    if (r < n) {
      if (!slotKey(s, big, a) || !slotKey(s, r, b)) return false;
      if (strcmp(a, b) < 0) big = r;
    }
    if (big == root) return true;
    swapSlots(s, root, big);
    root = big;
  }
}

bool sortIndex(PackStore* s) {
  const uint32_t n = s->count;
  if (n < 2) return true;
  for (uint32_t i = n / 2; i-- > 0;)
    if (!siftDown(s, i, n)) return false;
  for (uint32_t e = n - 1; e > 0; --e) {
    swapSlots(s, 0, e);
    if (!siftDown(s, 0, e)) return false;
  }
  return true;
}

// First slot whose key is not smaller than `key`.
bool lowerBound(PackStore* s, const char* key, uint32_t* pos) {
  uint32_t lo = 0, hi = s->count;
  while (lo < hi) {
    const uint32_t mid = lo + (hi - lo) / 2;
    int c;
    if (!compareSlot(s, mid, key, &c)) return false;
    if (c < 0) lo = mid + 1;
    else hi = mid;
  }
  *pos = lo;
  return true;
}

// Slot of `key`, found by key CRC and then the key bytes; -1 when absent; -2 on a read failure.
int32_t findSlot(PackStore* s, const char* key, uint32_t key_len) {
  const uint32_t crc = sig::crc32(reinterpret_cast<const uint8_t*>(key), key_len);
  for (uint32_t i = 0; i < s->count; ++i) {
    if (s->idx[i].key_crc != crc || s->idx[i].key_len != key_len) continue;
    int c;
    if (!compareSlot(s, i, key, &c)) return -2;
    if (c == 0) return int32_t(i);
  }
  return -1;
}

// The cache row of slot i, from the record; the slot's index entry (offset, lengths) is already set.
void setCache(PackStore* s, uint32_t i, const char* key, const uint8_t* rec, uint32_t rec_len) {
  if (!s->cache) return;
  RowCache& r = s->cache[i];
  memset(&r, 0, sizeof r);
  memcpy(r.key, key, s->idx[i].key_len);
  if (sig::decodeProfile(rec, rec_len, &s->scratch) == sig::Status::Ok) memcpy(r.name, s->scratch.name, 64);
  r.rec_len = uint16_t(rec_len);
  r.crc = rec_len >= 4 ? get32(rec + rec_len - 4) : 0;
  r.off = s->idx[i].off;
}

void insertSlot(PackStore* s, uint32_t pos, const IndexEntry& e) {
  for (uint32_t i = s->count; i > pos; --i) {
    s->idx[i] = s->idx[i - 1];
    if (s->cache) s->cache[i] = s->cache[i - 1];
  }
  s->idx[pos] = e;
  ++s->count;
}

void removeSlot(PackStore* s, uint32_t pos) {
  if (s->scanning) {                                         // order is restored after the scan
    s->idx[pos] = s->idx[s->count - 1];
    if (s->cache) s->cache[pos] = s->cache[s->count - 1];
    --s->count;
    return;
  }
  for (uint32_t i = pos; i + 1 < s->count; ++i) {
    s->idx[i] = s->idx[i + 1];
    if (s->cache) s->cache[i] = s->cache[i + 1];
  }
  --s->count;
}

uint32_t liveBytes(const PackStore* s) {
  uint32_t n = kHeaderBytes;
  for (uint32_t i = 0; i < s->count; ++i) n += entryBytes(s->idx[i].key_len, s->idx[i].rec_len);
  return n;
}

struct Ent { uint8_t kind, key_len; uint16_t rec_len; uint32_t seq, next; };

// Reads and checks the entry at `off` into s->buf (header, then body). false: not a valid entry (*io = false)
// or a failed read (*io = true).
bool readEntry(PackStore* s, uint32_t off, uint32_t file_size, int64_t last_seq, Ent* e, bool* io) {
  *io = false;
  if (file_size < kEntryHeaderBytes || off > file_size - kEntryHeaderBytes) return false;
  uint8_t* b = s->buf;
  if (!s->f.readAt(s->f.ctx, 0, off, b, kEntryHeaderBytes)) { *io = true; return false; }
  if (get16(b) != kSync) return false;
  const uint8_t kind = b[2], kl = b[3];
  const uint16_t rl = get16(b + 4);
  if (kind != kKindRecord && kind != kKindTomb) return false;
  if (kl < 1 || kl > kMaxKeyBytes || get16(b + 6) != 0) return false;
  if (kind == kKindRecord && (rl < sig::kMinRecordBytes || rl > sig::kMaxRecordBytes)) return false;
  if (kind == kKindTomb && rl != 0) return false;
  const uint32_t total = entryBytes(kl, rl);
  if (total > file_size - off) return false;
  const uint32_t body = uint32_t(kl) + rl;
  if (!s->f.readAt(s->f.ctx, 0, off + kEntryHeaderBytes, b + kEntryHeaderBytes, body)) { *io = true; return false; }
  if (entryCrc(b, body) != get32(b + 12)) return false;
  const uint32_t seq = get32(b + 8);
  if (int64_t(seq) <= last_seq) return false;
  e->kind = kind;
  e->key_len = kl;
  e->rec_len = rl;
  e->seq = seq;
  e->next = off + total;
  return true;
}

// Applies the entry in s->buf (a scan, in file order). Io only on a failed read.
Err applyEntry(PackStore* s, const Ent& e, uint32_t off) {
  char key[64];
  memset(key, 0, sizeof key);
  memcpy(key, s->buf + kEntryHeaderBytes, e.key_len);
  const int32_t slot = findSlot(s, key, e.key_len);
  if (slot == -2) return Err::Io;
  if (e.kind == kKindTomb) {
    if (slot >= 0) removeSlot(s, uint32_t(slot));
    return Err::Ok;
  }
  const uint8_t* rec = s->buf + kEntryHeaderBytes + e.key_len;
  if (slot >= 0) {
    IndexEntry& x = s->idx[slot];
    x.off = off;
    x.rec_len = e.rec_len;
    setCache(s, uint32_t(slot), key, rec, e.rec_len);
    return Err::Ok;
  }
  if (s->count >= s->idx_cap) {            // more live keys than the index: read-only, counted
    s->st.overflow = 1;
    ++s->st.dropped;
    return Err::Ok;
  }
  uint32_t pos = s->count;
  if (!s->scanning && !lowerBound(s, key, &pos)) return Err::Io;
  IndexEntry x;
  x.off = off;
  x.key_crc = sig::crc32(reinterpret_cast<const uint8_t*>(key), e.key_len);
  x.rec_len = e.rec_len;
  x.key_len = e.key_len;
  x.flags = 0;
  insertSlot(s, pos, x);
  setCache(s, pos, key, rec, e.rec_len);
  return Err::Ok;
}

// A new store: header appended and synced.
Err newStore(PackStore* s) {
  uint8_t h[kHeaderBytes];
  makeHeader(h, 0);
  if (!s->f.append(s->f.ctx, 0, h, kHeaderBytes) || !s->f.sync(s->f.ctx, 0)) return Err::Io;
  s->end = kHeaderBytes;
  s->last_seq = 0;
  return Err::Ok;
}

// Rule 1a-1c: the file must end where the store thinks it does; one append and a sync; on failure the
// append is undone (best effort) and the result is Io. The caller changes the index afterwards.
Err ioOrFull(const PackStore* s) { return (s->f.noSpace != nullptr && s->f.noSpace(s->f.ctx)) ? Err::Full : Err::Io; }

Err writeEntry(PackStore* s, uint32_t n) {
  uint32_t sz;
  if (!s->f.size(s->f.ctx, 0, &sz)) return Err::Io;
  if (sz > s->end) {
    if (!s->f.truncate(s->f.ctx, 0, s->end)) return Err::Io;
  } else if (sz < s->end) {
    return Err::Io;
  }
  if (!s->f.append(s->f.ctx, 0, s->buf, n) || !s->f.sync(s->f.ctx, 0)) {
    const Err why = ioOrFull(s);
    s->f.truncate(s->f.ctx, 0, s->end);
    return why;
  }
  return Err::Ok;
}

// The state gate of put, delete: the answer, or Ok.
Err writeGate(const PackStore* s) {
  if (s->mode == kVersion) return Err::Version;
  if (s->mode == kFailed) return Err::Io;
  if (s->st.overflow) return Err::Full;
  if (s->st.damaged || s->mode == kBlocked) return Err::Damaged;
  return Err::Ok;
}

// Makes room for one entry of `need` bytes (and a new key when `is_new`): a compaction, once, when dead
// entries exist. Ok when it fits afterwards, Full when it does not, Io when the compaction failed.
Err makeRoom(PackStore* s, uint32_t need, bool is_new) {
  const bool over = (is_new && s->count >= s->idx_cap) || uint64_t(s->end) + need > s->max_bytes;
  if (!over) return Err::Ok;
  if (s->end > liveBytes(s)) {
    const Err c = compact(s);
    if (c != Err::Ok) return c;
  }
  const bool still = (is_new && s->count >= s->idx_cap) || uint64_t(s->end) + need > s->max_bytes;
  return still ? Err::Full : Err::Ok;
}

// The commit renamed (or may have renamed) the temporary but reported a failure: the index may describe the
// old file. Rebuild it from the file as it is now; if that fails too, the store answers Io until the next open.
Err reopenAfterCommit(PackStore* s) {
  s->f.removeTemp(s->f.ctx);
  const FileOps f = s->f;
  IndexEntry* const idx = s->idx;
  RowCache* const cache = s->cache;
  uint8_t* const buf = s->buf;
  const uint32_t idx_cap = s->idx_cap, buf_cap = s->buf_cap, max_bytes = s->max_bytes;
  memset(static_cast<void*>(s), 0, sizeof *s);
  s->f = f;
  s->idx = idx;
  s->cache = cache;
  s->buf = buf;
  s->idx_cap = idx_cap;
  s->buf_cap = buf_cap;
  s->max_bytes = max_bytes;
  const Err r = openScan(s);
  if (r == Err::Ok || r == Err::Damaged || r == Err::Version) return Err::Io;   // consistent with the file, the compaction is not confirmed
  s->count = 0;
  s->end = 0;
  s->mode = kFailed;
  return Err::Io;
}

// Writes the live records, except slot `skip` (-1: none), into the temporary, commits it and renumbers the
// index. A skipped key is deleted by this: it needs no room in the pack.
Err compactImpl(PackStore* s, int32_t skip) {
  if (s == nullptr) return Err::BadArgs;
  if (s->mode == kVersion) return Err::Version;
  if (s->mode == kFailed) return Err::Io;
  if (s->st.overflow) return Err::Full;                      // the keys that did not fit would be erased
  uint32_t tmp;
  if (!s->f.size(s->f.ctx, 1, &tmp)) return Err::Io;
  if (tmp > 0 && !s->f.removeTemp(s->f.ctx)) return Err::Io;
  bool ok = true;
  uint8_t h[kHeaderBytes];
  makeHeader(h, 0);
  ok = s->f.append(s->f.ctx, 1, h, kHeaderBytes);
  uint32_t written = 0;
  for (uint32_t i = 0; ok && i < s->count; ++i) {            // key order: the compacted pack is sorted
    if (int32_t(i) == skip) continue;
    const IndexEntry x = s->idx[i];
    const uint32_t total = entryBytes(x.key_len, x.rec_len), body = uint32_t(x.key_len) + x.rec_len;
    ok = s->f.readAt(s->f.ctx, 0, x.off, s->buf, total) && get16(s->buf) == kSync && entryCrc(s->buf, body) == get32(s->buf + 12);
    if (!ok) break;
    put32(s->buf + 8, ++written);                            // renumbered from 1: the new header's base is 0
    put32(s->buf + 12, entryCrc(s->buf, body));
    ok = s->f.append(s->f.ctx, 1, s->buf, total);
  }
  Err why = Err::Io;
  if (!ok) why = ioOrFull(s);
  ok = ok && s->f.sync(s->f.ctx, 1);
  if (!ok) {
    s->f.removeTemp(s->f.ctx);
    return why;
  }
  if (!s->f.commitTemp(s->f.ctx)) return reopenAfterCommit(s);
  if (skip >= 0) removeSlot(s, uint32_t(skip));
  uint32_t o = kHeaderBytes;
  for (uint32_t k = 0; k < s->count; ++k) {
    s->idx[k].off = o;
    if (s->cache) s->cache[k].off = o;
    o += entryBytes(s->idx[k].key_len, s->idx[k].rec_len);
  }
  s->end = o;
  s->entries = s->count;
  s->last_seq = s->count;
  s->st.damaged = 0;
  s->mode = 0;
  return Err::Ok;
}

}  // namespace

const char* errName(Err e) {
  switch (e) {
    case Err::Ok: return "Ok";
    case Err::NotFound: return "NotFound";
    case Err::BadRecord: return "BadRecord";
    case Err::BadKey: return "BadKey";
    case Err::TooLarge: return "TooLarge";
    case Err::Full: return "Full";
    case Err::Io: return "Io";
    case Err::Damaged: return "Damaged";
    case Err::BadArgs: return "BadArgs";
    case Err::Version: return "Version";
  }
  return "Unknown";
}

// The part of open() that reads the file: the fields of *s (file, index, buffers) are set, the rest is zero.
Err openScan(PackStore* s) {
  const FileOps& f = s->f;
  uint32_t sz;
  if (!f.size(f.ctx, 0, &sz)) return Err::Io;
  bool valid = false;
  uint32_t base_seq = 0;
  if (sz >= kHeaderBytes) {
    if (!f.readAt(f.ctx, 0, 0, s->buf, kHeaderBytes)) return Err::Io;
    valid = headerValid(s->buf);
    base_seq = get32(s->buf + 8);
    if (valid && get16(s->buf + 4) > kVersionNow) {          // a newer file: not touched, not read further
      s->mode = kVersion;
      return Err::Version;
    }
    if (valid && get16(s->buf + 4) != kVersionNow) valid = false;
  }
  uint32_t tmp;
  if (!f.size(f.ctx, 1, &tmp)) return Err::Io;
  if (tmp > 0 && !f.removeTemp(f.ctx)) return Err::Io;       // left by an earlier failure

  if (sz < kHeaderBytes) {                                   // a new store, or a header cut by a power failure
    if (sz > 0) {
      if (!f.truncate(f.ctx, 0, 0)) return Err::Io;
      s->st.truncated_at_open = 1;
    }
    return newStore(s);
  }

  uint32_t off = kHeaderBytes, entries = 0;
  int64_t last = -1;
  bool damaged = false;
  s->scanning = 1;
  while (off < sz) {
    Ent e;
    bool io;
    if (readEntry(s, off, sz, last, &e, &io)) {
      const Err a = applyEntry(s, e, off);
      if (a != Err::Ok) return a;
      last = e.seq;
      off = e.next;
      ++entries;
      continue;
    }
    if (io) return Err::Io;
    uint32_t o = off + 4;
    bool found = false;
    while (o + kEntryHeaderBytes <= sz) {                    // a valid entry at a later multiple of 4?
      if (readEntry(s, o, sz, last, &e, &io)) { found = true; break; }
      if (io) return Err::Io;
      o += 4;
    }
    if (!found) break;                                       // torn tail: the data ends at `off`
    damaged = true;
    off = o;
  }
  s->scanning = 0;
  if (!sortIndex(s)) return Err::Io;
  const bool torn = off < sz;
  s->end = off;
  s->entries = entries;
  s->last_seq = last >= 0 ? uint32_t(last) : (valid ? base_seq : 0);

  if (!valid) {
    if (sz == kHeaderBytes) {                                // nothing but a bad header: a new store
      if (!f.truncate(f.ctx, 0, 0)) return Err::Io;
      s->count = 0;
      s->entries = 0;
      return newStore(s);
    }
    if (entries == 0) {                                      // no valid entry: not reformatted, compact() starts again
      s->mode = kBlocked;
      s->count = 0;
      s->st.overflow = 0;
      s->st.dropped = 0;
      return Err::Damaged;
    }
    damaged = true;
  }
  if (damaged) {
    s->st.damaged = 1;
  } else if (torn) {                                         // rule 4: truncated, the store stays writable
    if (f.truncate(f.ctx, 0, off)) s->st.truncated_at_open = 1;
  }
  return Err::Ok;
}

Err open(PackStore* s, const FileOps& f, IndexEntry* idx, uint32_t idx_cap, uint8_t* entry_buf, uint32_t entry_cap,
         uint32_t max_bytes, RowCache* cache, uint32_t cache_cap) {
  if (s == nullptr || idx == nullptr || entry_buf == nullptr || idx_cap == 0 || entry_cap < kMaxEntryBytes ||
      f.size == nullptr || f.readAt == nullptr || f.append == nullptr || f.sync == nullptr || f.truncate == nullptr ||
      f.commitTemp == nullptr || f.removeTemp == nullptr)
    return Err::BadArgs;
  if (cache != nullptr && cache_cap < idx_cap) return Err::BadArgs;
  memset(static_cast<void*>(s), 0, sizeof *s);   // FileOps has a default member initializer
  s->f = f;
  s->idx = idx;
  s->cache = cache;
  s->buf = entry_buf;
  s->idx_cap = idx_cap;
  s->buf_cap = entry_cap;
  s->max_bytes = max_bytes;

  const Err e = openScan(s);
  if (e == Err::Io) {                  // a failed scan leaves a half-built index: refuse every use until a reboot
    s->scanning = 0;
    s->mode = kFailed;
  }
  return e;
}

Err put(PackStore* s, const uint8_t* rec, uint16_t len, char out_key[64], uint32_t* out_crc) {
  if (s == nullptr || rec == nullptr || out_key == nullptr || out_crc == nullptr) return Err::BadArgs;
  const Err g = writeGate(s);
  if (g != Err::Ok) return g;
  if (len > sig::kMaxRecordBytes) return Err::TooLarge;
  const sig::Status v = sig::decodeProfile(rec, len, &s->scratch);
  if (v == sig::Status::BadKey) return Err::BadKey;
  if (v != sig::Status::Ok) return Err::BadRecord;
  char key[64];
  memcpy(key, s->scratch.key, 64);
  const uint32_t klen = uint32_t(strlen(key));
  const uint32_t need = entryBytes(klen, len);

  int32_t slot = findSlot(s, key, klen);
  if (slot == -2) return Err::Io;
  const Err room = makeRoom(s, need, slot < 0);
  if (room != Err::Ok) return room;
  slot = findSlot(s, key, klen);                             // a compaction may have moved the slots
  if (slot == -2) return Err::Io;
  uint32_t pos = 0;
  if (slot < 0 && !lowerBound(s, key, &pos)) return Err::Io;   // before anything is written

  const uint32_t at = s->end;
  const uint32_t n = buildEntry(s, kKindRecord, key, klen, rec, len);
  const Err w = writeEntry(s, n);
  if (w != Err::Ok) return w;

  s->end = at + n;
  ++s->last_seq;
  ++s->entries;
  if (slot >= 0) {
    s->idx[slot].off = at;
    s->idx[slot].rec_len = len;
    pos = uint32_t(slot);
  } else {
    IndexEntry x;
    x.off = at;
    x.key_crc = sig::crc32(reinterpret_cast<const uint8_t*>(key), klen);
    x.rec_len = len;
    x.key_len = uint8_t(klen);
    x.flags = 0;
    insertSlot(s, pos, x);
  }
  setCache(s, pos, key, rec, len);
  memset(out_key, 0, 64);
  memcpy(out_key, key, klen);
  *out_crc = get32(rec + len - 4);
  return Err::Ok;
}

Err get(PackStore* s, const char* key, uint8_t* dst, uint16_t cap, uint16_t* out_len) {
  if (s == nullptr || key == nullptr || dst == nullptr || out_len == nullptr) return Err::BadArgs;
  if (s->mode == kVersion) return Err::Version;
  if (s->mode == kFailed) return Err::Io;
  uint32_t klen;
  if (!keyBytesOk(key, &klen)) return Err::BadKey;
  const int32_t slot = findSlot(s, key, klen);
  if (slot == -2) return Err::Io;
  if (slot < 0) return Err::NotFound;
  const IndexEntry x = s->idx[slot];
  if (cap < x.rec_len) return Err::TooLarge;
  if (!s->f.readAt(s->f.ctx, 0, x.off + kEntryHeaderBytes + x.key_len, dst, x.rec_len)) return Err::Io;
  const uint32_t body = x.rec_len - 4u;
  if (sig::crc32(dst, body) != get32(dst + body)) return Err::Io;   // the medium changed under a verified entry
  *out_len = x.rec_len;
  return Err::Ok;
}

Err del(PackStore* s, const char* key) {
  if (s == nullptr || key == nullptr) return Err::BadArgs;
  const Err g = writeGate(s);
  if (g != Err::Ok) return g;
  uint32_t klen;
  if (!keyBytesOk(key, &klen)) return Err::BadKey;
  const int32_t slot = findSlot(s, key, klen);
  if (slot == -2) return Err::Io;
  if (slot < 0) return Err::NotFound;
  if (uint64_t(s->end) + entryBytes(klen, 0) > s->max_bytes) {
    // No room for a tombstone: a delete must still work. The compaction leaves this key out, which needs no room.
    return compactImpl(s, slot);
  }
  const uint32_t at = s->end;
  const uint32_t n = buildEntry(s, kKindTomb, key, klen, nullptr, 0);
  const Err w = writeEntry(s, n);
  if (w != Err::Ok) return w;
  s->end = at + n;
  ++s->last_seq;
  ++s->entries;
  removeSlot(s, uint32_t(slot));
  return Err::Ok;
}

uint32_t list(PackStore* s, uint32_t from, Row* rows, uint32_t max) {
  if (s == nullptr || rows == nullptr || s->mode == kVersion || s->mode == kFailed || from >= s->count) return 0;
  uint32_t n = s->count - from;
  if (n > max) n = max;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t slot = from + i;
    const IndexEntry& x = s->idx[slot];
    Row& r = rows[i];
    memset(&r, 0, sizeof r);
    r.rec_len = x.rec_len;
    if (s->cache) {
      memcpy(r.key, s->cache[slot].key, 64);
      r.crc = s->cache[slot].crc;
      continue;
    }
    uint8_t tail[4];
    if (!s->f.readAt(s->f.ctx, 0, x.off + kEntryHeaderBytes, reinterpret_cast<uint8_t*>(r.key), x.key_len) ||
        !s->f.readAt(s->f.ctx, 0, x.off + kEntryHeaderBytes + x.key_len + x.rec_len - 4u, tail, 4))
      return i;
    r.crc = get32(tail);
  }
  return n;
}

Err name(PackStore* s, const char* key, char out_name[64]) {
  if (s == nullptr || key == nullptr || out_name == nullptr) return Err::BadArgs;
  if (s->mode == kVersion) return Err::Version;
  if (s->mode == kFailed) return Err::Io;
  uint32_t klen;
  if (!keyBytesOk(key, &klen)) return Err::BadKey;
  const int32_t slot = findSlot(s, key, klen);
  if (slot == -2) return Err::Io;
  if (slot < 0) return Err::NotFound;
  memset(out_name, 0, 64);
  if (s->cache) {
    memcpy(out_name, s->cache[slot].name, 64);
    return Err::Ok;
  }
  const IndexEntry x = s->idx[slot];
  if (!s->f.readAt(s->f.ctx, 0, x.off + kEntryHeaderBytes + x.key_len, s->buf, x.rec_len)) return Err::Io;
  if (sig::decodeProfile(s->buf, x.rec_len, &s->scratch) == sig::Status::Ok) memcpy(out_name, s->scratch.name, 64);
  return Err::Ok;
}

Err compact(PackStore* s) { return compactImpl(s, -1); }

Stats stats(const PackStore* s) {
  Stats r;
  memset(&r, 0, sizeof r);
  if (s == nullptr) return r;
  r.records = s->count;
  r.live_bytes = liveBytes(s);
  r.file_bytes = s->end;
  r.generation = s->entries;
  r.dropped = s->st.dropped;
  r.damaged = s->st.damaged;
  r.overflow = s->st.overflow;
  r.truncated_at_open = s->st.truncated_at_open;
  return r;
}

}  // namespace rec
