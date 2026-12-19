// core/rec_store/PackStore.h - the append-only record store (cycle 20, plan 20 sections 6.4 and 21.5).
// Pack file v1: contracts/profile_store/README.md. No allocation: the caller lends the index, one
// entry buffer and, optionally, a row cache. The file system sits behind rec::FileOps.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sig_model/Profile.h"

namespace rec {

// The underlying type is fixed in ports/IRecordStore.h as well.
enum class Err : uint8_t { Ok = 0, NotFound, BadRecord, BadKey, TooLarge, Full, Io, Damaged, BadArgs, Version };

constexpr uint32_t kHeaderBytes = 16;
constexpr uint32_t kEntryHeaderBytes = 16;
constexpr uint32_t kMaxKeyBytes = 63;
constexpr uint32_t kMaxEntryBytes = 16 + 64 + 1248;    // 1,328: header, 63 key + 1,247 record, padded to 4

struct FileOps {                         // file 0 = the pack, file 1 = the compaction temporary
  void* ctx;
  bool (*size)(void* ctx, int file, uint32_t* out);          // a missing file has size 0
  bool (*readAt)(void* ctx, int file, uint32_t off, uint8_t* dst, uint32_t n);
  bool (*append)(void* ctx, int file, const uint8_t* src, uint32_t n);   // false: no space or I/O error
  bool (*sync)(void* ctx, int file);                         // false: the data may not be durable
  bool (*truncate)(void* ctx, int file, uint32_t size);
  bool (*commitTemp)(void* ctx);                             // file 1 replaces file 0, atomically
  bool (*removeTemp)(void* ctx);
  // Optional (null: not known). True when the last failed append or sync failed for lack of space; the
  // store then answers Full, not Io, and the file is left as before.
  bool (*noSpace)(void* ctx) = nullptr;
};

struct IndexEntry { uint32_t off; uint32_t key_crc; uint16_t rec_len; uint8_t key_len; uint8_t flags; };

// What a platform may keep in RAM so that list and key lookup read no file (plan 21.5, D-L25).
// One per index slot, in the same order as the index (sorted by key bytes). sizeof is 140.
struct RowCache { char key[64]; char name[64]; uint16_t rec_len; uint32_t crc; uint32_t off; };

struct Stats {
  uint32_t records;       // live keys
  uint32_t live_bytes;    // 16 + the entry sizes of the live records
  uint32_t file_bytes;    // end offset of the valid data
  uint32_t generation;    // valid entries at open, +1 per put or delete, live records after a compaction
  uint32_t dropped;       // live keys that did not fit the index
  uint8_t damaged;        // 1: writes are refused until compact() succeeds
  uint8_t overflow;       // 1: more live keys than idx_cap; put, delete and compact answer Full
  uint8_t truncated_at_open;   // 1: a torn tail or a cut header was truncated at open
};

struct Row { char key[64]; uint16_t rec_len; uint32_t crc; };   // crc: the record's own CRC (its last 4 bytes)

// Plain data. The fields are private to PackStore.cpp; a caller only lends and passes the address.
struct PackStore {
  FileOps f;
  IndexEntry* idx;
  RowCache* cache;
  uint8_t* buf;
  uint32_t idx_cap, buf_cap, max_bytes;
  uint32_t count;          // live keys in idx
  uint32_t end;            // end offset of the valid data
  uint32_t last_seq;
  uint32_t entries;        // valid entries counted in generation
  uint8_t mode;            // 0 normal, 1 blocked (header and entries unusable until compact()), 2 newer file version, 3 failed (index lost after a commit: every call answers Io until the next open)
  uint8_t scanning;        // open() is reading entries: the index is filled unsorted and sorted once at the end
  Stats st;
  sig::Profile scratch;    // the validation of put and the name of a cached row decode into this
};

// Returns Ok, Io, Version (the file is not touched; every later call answers Version), Damaged (no
// valid entry: zero records, the file untouched; compact() starts again), or BadArgs.
// `cache` may be null; with a cache, cache_cap must be at least idx_cap.
Err open(PackStore* s, const FileOps& f, IndexEntry* idx, uint32_t idx_cap, uint8_t* entry_buf,
         uint32_t entry_cap, uint32_t max_bytes, RowCache* cache = nullptr, uint32_t cache_cap = 0);
Err put(PackStore* s, const uint8_t* rec, uint16_t len, char out_key[64], uint32_t* out_crc);
Err get(PackStore* s, const char* key, uint8_t* dst, uint16_t cap, uint16_t* out_len);
Err del(PackStore* s, const char* key);
// Rows ordered by key bytes, from rank `from`. Returns the number of rows written (0 past the end).
uint32_t list(PackStore* s, uint32_t from, Row* rows, uint32_t max);
// The display name of a stored record (empty when the record cannot be decoded). Cached: no file read.
Err name(PackStore* s, const char* key, char out_name[64]);
Err compact(PackStore* s);
Stats stats(const PackStore* s);
const char* errName(Err e);

}  // namespace rec
