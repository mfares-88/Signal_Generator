// test_sig_codec_fuzz.cpp - structured fuzz of the record decoder behind a valid CRC (cycle 13, G2).
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined
//   -fno-sanitize-recover=all -Icore test/test_sig_codec_fuzz.cpp core/sig_model/Profile.cpp
//   core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp
// Every record under test lives in a malloc block of exactly len + 1 bytes and is decoded from
// offset 1 (an odd address); a read past the end hits the AddressSanitizer red zone. The output
// Profile has a heap block of its own, so a write past pool[511] is caught.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "sig_codec/Record.h"
#include "sig_model/Profile.h"
#include "sig_golden_profiles.h"
#include "sig_test_util.h"

using namespace sig;
using namespace sigtest;

static const char* kDefaultFixture = "contracts/fixtures/profile_records/profile_records.json";

// Decodes `b` from a heap block of len + 1 bytes at the given offset (0 or 1) into a heap Profile.
static Status decodeExact(const std::vector<uint8_t>& b, size_t offset, Profile* out) {
  uint8_t* blk = static_cast<uint8_t*>(malloc(b.size() + 1));
  if (!blk) { printf("FAIL %s:%d out of memory\n", __FILE__, __LINE__); exit(2); }
  memset(blk, 0xEE, b.size() + 1);
  if (!b.empty()) memcpy(blk + offset, b.data(), b.size());
  const Status s = decodeProfile(blk + offset, b.size(), out);
  free(blk);
  return s;
}

static std::vector<uint8_t> withCrc(std::vector<uint8_t> body) {
  const uint32_t c = crc32(body.data(), body.size());
  for (int i = 0; i < 4; ++i) body.push_back(uint8_t(c >> (8 * i)));
  return body;
}

static std::vector<uint8_t> encodeHeap(const Profile& p, Status* st) {
  const size_t n = encodedSize(p);
  std::vector<uint8_t> out;
  if (n == 0) { *st = encodeProfile(p, nullptr, 0, nullptr); return out; }
  uint8_t* blk = static_cast<uint8_t*>(malloc(n));        // exactly encodedSize bytes
  size_t len = 0;
  *st = encodeProfile(p, blk, n, &len);
  if (*st == Status::Ok) out.assign(blk, blk + len);
  free(blk);
  return out;
}

// Offsets (within the body) of the run / edge count fields of a valid record, and their width.
struct CountField { size_t off; int width; };
static std::vector<CountField> countFields(const std::vector<uint8_t>& rec) {
  std::vector<CountField> out;
  if (rec.size() < 16) return out;
  const uint8_t flags = rec[2];
  size_t pos = 6 + rec[3] + rec[4] + rec[5];
  for (int ch = 0; ch < 3; ++ch) {
    if (!(flags & (1u << ch))) continue;
    if (pos + 3 > rec.size()) break;
    const unsigned mode = rec[pos] & 3u;
    if (mode == 2) {
      if (pos + 5 > rec.size()) break;
      out.push_back({pos + 3, 2});
      pos += 5 + 2u * (rec[pos + 3] | (rec[pos + 4] << 8));
    } else {
      if (pos + 8 > rec.size()) break;
      if (mode == 1) { out.push_back({pos + 7, 1}); pos += 8 + 2u * rec[pos + 7]; }
      else pos += 7;
    }
  }
  return out;
}

static void mutate(Xorshift32& r, std::vector<uint8_t>* body, const std::vector<CountField>& counts) {
  std::vector<uint8_t>& b = *body;
  switch (r.below(5)) {
    case 0:  // one body byte set to a random value
      if (!b.empty()) b[r.below(uint32_t(b.size()))] = uint8_t(r.next());
      break;
    case 1: {  // flags, key_len, name_len or tags_len set to a random byte
      const size_t at = 2 + r.below(4);
      if (at < b.size()) b[at] = uint8_t(r.next());
      break;
    }
    case 2: {  // a run or edge count set to a random value
      if (counts.empty()) break;
      static const uint32_t pick[] = {0, 1, 255, 600, 0xFFFF};
      const CountField& cf = counts[r.below(uint32_t(counts.size()))];
      const uint32_t v = r.below(3) == 0 ? r.next() & 0xFFFF : pick[r.below(5)];
      if (cf.off + cf.width <= b.size()) {
        b[cf.off] = uint8_t(v);
        if (cf.width == 2) b[cf.off + 1] = uint8_t(v >> 8);
      }
      break;
    }
    case 3: {  // a random range of body bytes deleted
      if (b.empty()) break;
      const size_t at = r.below(uint32_t(b.size()));
      const size_t n = 1 + r.below(uint32_t(b.size() - at < 40 ? b.size() - at : 40));
      b.erase(b.begin() + at, b.begin() + at + n);
      break;
    }
    default: {  // random bytes inserted (total up to 1,300 B so RecTooLong occurs)
      const size_t at = b.empty() ? 0 : r.below(uint32_t(b.size() + 1));
      size_t n = r.below(40) == 0 ? 1250 : 1 + r.below(r.below(8) == 0 ? 200 : 12);
      if (b.size() + n > 1296) n = 1296 > b.size() ? 1296 - b.size() : 0;
      std::vector<uint8_t> ins(n);
      for (uint8_t& v : ins) v = uint8_t(r.next());
      b.insert(b.begin() + at, ins.begin(), ins.end());
      break;
    }
  }
}

static void testFixtureOnHeap(const RecordFixture& fx, Profile* out) {
  CHECK_EQ(fx.records.size(), kGoldenCount);
  CHECK_EQ(fx.negatives.size(), 57);
  for (size_t offset = 0; offset < 2; ++offset) {
    for (const FixtureRecord& r : fx.records) {
      memset(out, 0x77, sizeof *out);
      const Status s = decodeExact(r.bytes, offset, out);
      ++checks();
      if (s != Status::Ok) {
        char m[160]; snprintf(m, sizeof m, "record %s offset %zu: %s", r.name.c_str(), offset, statusName(s));
        fail(__FILE__, __LINE__, m);
      }
    }
    for (const FixtureRecord& r : fx.negatives) {
      memset(out, 0x77, sizeof *out);
      const Status s = decodeExact(r.bytes, offset, out);
      ++checks();
      if ((int)s != (int)r.status) {
        char m[200]; snprintf(m, sizeof m, "negative %s offset %zu: %d, want %lld", r.name.c_str(), offset,
                              (int)s, r.status);
        fail(__FILE__, __LINE__, m);
      }
      CHECK(allZero(out, sizeof *out));
    }
  }
}

static void testStructuredFuzz(const RecordFixture& fx, Profile* out, Profile* tmp) {
  Xorshift32 r(0xF0221E55u);
  std::map<int, int> hist;
  long long nonOk = 0, okCount = 0;
  for (int i = 0; i < 20000; ++i) {
    std::vector<uint8_t> rec;
    if (r.below(2) == 0) {
      rec = fx.records[r.below(uint32_t(fx.records.size()))].bytes;
    } else {
      randomProfile(r, tmp);
      Status es;
      rec = encodeHeap(*tmp, &es);
      CHECK_EQ((int)es, (int)Status::Ok);
    }
    if (rec.size() < 4) continue;
    const std::vector<CountField> counts = countFields(rec);
    std::vector<uint8_t> body(rec.begin(), rec.end() - 4);
    const uint32_t ops = 1 + r.below(3);
    for (uint32_t k = 0; k < ops; ++k) mutate(r, &body, counts);
    const std::vector<uint8_t> in = withCrc(body);          // the CRC is recomputed
    memset(out, 0x77, sizeof *out);
    const Status s = decodeExact(in, 1, out);   // odd address
    ++hist[(int)s];
    if (s == Status::Ok) {
      ++okCount;
      CHECK_EQ((int)validateProfile(*out), (int)Status::Ok);
      Status es;
      const std::vector<uint8_t> again = encodeHeap(*out, &es);
      ++checks();
      if (es != Status::Ok || again != in) {
        char m[120]; snprintf(m, sizeof m, "case %d: decoded record does not re-encode identically", i);
        fail(__FILE__, __LINE__, m);
      }
    } else {
      ++nonOk;
      ++checks();
      if (!allZero(out, sizeof *out)) {
        char m[120]; snprintf(m, sizeof m, "case %d: status %d but profile not all-zero", i, (int)s);
        fail(__FILE__, __LINE__, m);
      }
    }
  }
  int distinct = 0;
  for (const auto& kv : hist) if (kv.first != (int)Status::Ok) ++distinct;
  printf("fuzz: 20000 cases, %lld Ok, %lld rejected, %d distinct rejection statuses:", okCount, nonOk, distinct);
  for (const auto& kv : hist) printf(" %s=%d", statusName(Status(kv.first)), kv.second);
  printf("\n");
  CHECK(nonOk >= 2000);
  CHECK(distinct >= 6);
}

static void testEncodeExact(Profile* p) {
  for (int i = 0; i < kGoldenCount; ++i) {
    CHECK(buildGolden(i, p));
    Status st;
    const std::vector<uint8_t> enc = encodeHeap(*p, &st);   // malloc block of exactly encodedSize
    CHECK_EQ((int)st, (int)Status::Ok);
    CHECK_EQ(enc.size(), encodedSize(*p));
  }
}

int main(int argc, char** argv) {
  const char* path = kDefaultFixture;
  for (int i = 1; i + 1 < argc; ++i)
    if (strcmp(argv[i], "--fixture") == 0) path = argv[i + 1];
  RecordFixture fx;
  if (!loadRecordFixture(path, &fx)) {
    printf("FAIL %s:%d cannot read fixture %s\n", __FILE__, __LINE__, path);
    ++sigtest::failures();
    return sigtest::finish("test_sig_codec_fuzz");
  }
  Profile* out = static_cast<Profile*>(malloc(sizeof(Profile)));   // a heap block of its own
  Profile* tmp = static_cast<Profile*>(malloc(sizeof(Profile)));
  if (!out || !tmp) return 2;
  testFixtureOnHeap(fx, out);
  testStructuredFuzz(fx, out, tmp);
  testEncodeExact(tmp);
  free(out);
  free(tmp);
  return sigtest::finish("test_sig_codec_fuzz");
}
