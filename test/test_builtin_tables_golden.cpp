// test_builtin_tables_golden.cpp - golden dump / guard of the 64 built-in tables (cycle 12, G1).
//
//   (no argument) | --check [path]   render in memory, compare byte for byte with the fixture
//   --write [path]                   write the rendering (never run by the pipeline)
// Default path: contracts/fixtures/builtin_tables/builtin_tables.json (run from repo root).
// Build: g++ -std=c++17 -Wall -Wextra -Ilib/ckp_gen -Ilib/patterns <this file>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "builtin_tables_generated.h"
#include "pattern_legacy_index_generated.h"

static const char* kDefaultPath = "contracts/fixtures/builtin_tables/builtin_tables.json";

static int g_fail = 0;
#define FAILF(...)             \
  do {                         \
    ++g_fail;                  \
    printf("FAIL ");           \
    printf(__VA_ARGS__);       \
    printf("\n");              \
  } while (0)

// CRC-32/ISO-HDLC (reflected 0xEDB88320, init and final xor 0xFFFFFFFF).
static uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c & 1u) ? (c >> 1) ^ 0xEDB88320u : (c >> 1);
  }
  return c ^ 0xFFFFFFFFu;
}

static std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static std::string fmt(const char* f, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, f);
  vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  return std::string(buf);
}

static bool keyChars(const char* k) {
  if (!*k) return false;
  for (; *k; ++k) {
    char c = *k;
    bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    if (!ok) return false;
  }
  return true;
}

// Sanity checks on the source tables; failures are counted in g_fail.
static uint64_t validate() {
  const size_t n = builtin_pattern_count;
  if (n != 64) FAILF("count is %zu, expected 64", n);
  if (n != pattern_legacy_index_count)
    FAILF("count %zu != legacy table length %zu", n, (size_t)pattern_legacy_index_count);
  uint64_t total = 0;
  for (size_t i = 0; i < n; ++i) {
    const PatternRef& p = builtin_patterns[i];
    if (i < pattern_legacy_index_count && strcmp(p.name_key, pattern_legacy_index_to_key[i]) != 0)
      FAILF("name_key[%zu] '%s' != legacy '%s'", i, p.name_key, pattern_legacy_index_to_key[i]);
    if (!keyChars(p.name_key)) FAILF("bad characters in key '%s'", p.name_key);
    for (size_t j = 0; j < i; ++j)
      if (strcmp(builtin_patterns[j].name_key, p.name_key) == 0) FAILF("duplicate key '%s'", p.name_key);
    if (p.degrees != 360 && p.degrees != 720) FAILF("%s: degrees %u", p.name_key, (unsigned)p.degrees);
    if (p.slot_count < 1 || p.slot_count > 24576)
      FAILF("%s: slot_count %u", p.name_key, (unsigned)p.slot_count);
    uint8_t acc = 0;
    for (uint16_t s = 0; s < p.slot_count; ++s) {
      if (p.table[s] & ~0x07) {
        FAILF("%s: slot %u has bits outside 0x07", p.name_key, (unsigned)s);
        break;
      }
      acc |= p.table[s];
    }
    if (acc != p.channel_mask)
      FAILF("%s: OR of bytes 0x%02x != channel_mask 0x%02x", p.name_key, acc, p.channel_mask);
    total += p.slot_count;
  }
  if (total != 14205) FAILF("total slots %llu, expected 14205", (unsigned long long)total);
  return total;
}

static size_t legacyIndexOf(const char* key) {
  for (size_t i = 0; i < pattern_legacy_index_count; ++i)
    if (strcmp(pattern_legacy_index_to_key[i], key) == 0) return i;
  return (size_t)-1;
}

static std::string render(uint64_t total) {
  std::string o;
  o += "{\n";
  o += "  \"format\": \"siggen.builtin_tables\",\n";
  o += "  \"version\": 1,\n";
  o += "  \"source\": \"lib/patterns/builtin_tables_generated.h\",\n";
  o += "  \"byte_bits\": {\"crank\": 0, \"cam1\": 1, \"cam2\": 2},\n";
  o += "  \"crc32_algorithm\": \"CRC-32/ISO-HDLC over the raw table bytes (zlib.crc32)\",\n";
  o += fmt("  \"count\": %zu,\n", (size_t)builtin_pattern_count);
  o += fmt("  \"total_slots\": %llu,\n", (unsigned long long)total);
  o += "  \"patterns\": [\n";
  for (size_t i = 0; i < builtin_pattern_count; ++i) {
    const PatternRef& p = builtin_patterns[i];
    uint32_t bits;
    memcpy(&bits, &p.rpm_scaler, sizeof bits);
    std::string hex;
    for (uint16_t s = 0; s < p.slot_count; ++s) hex += fmt("%02x", (unsigned)p.table[s]);
    o += fmt("    {\"legacy_index\": %zu, \"name_key\": \"%s\", \"slot_count\": %u, \"degrees\": %u, "
             "\"channel_mask\": %u, \"rpm_scaler_f32\": \"%08x\", \"crc32\": \"%08x\", "
             "\"table_hex\": \"",
             legacyIndexOf(p.name_key), p.name_key, (unsigned)p.slot_count, (unsigned)p.degrees,
             (unsigned)p.channel_mask, (unsigned)bits, (unsigned)crc32(p.table, p.slot_count));
    o += hex;
    o += (i + 1 < builtin_pattern_count) ? "\"},\n" : "\"}\n";
  }
  o += "  ]\n";
  o += "}\n";
  return o;
}

static bool readFile(const char* path, std::string* out) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) out->append(buf, n);
  fclose(f);
  return true;
}

int main(int argc, char** argv) {
  bool write = false;
  const char* path = kDefaultPath;
  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--write") == 0) write = true;
    else if (strcmp(argv[i], "--check") == 0) write = false;
    else path = argv[i];
  }

  uint64_t total = validate();
  if (g_fail) return 1;
  std::string want = render(total);

  if (write) {
    FILE* f = fopen(path, "wb");
    if (!f || fwrite(want.data(), 1, want.size(), f) != want.size()) {
      FAILF("cannot write %s", path);
      if (f) fclose(f);
      return 1;
    }
    fclose(f);
    printf("builtin-tables-golden: wrote %s (%zu bytes)\n", path, want.size());
    return 0;
  }

  std::string have;
  if (!readFile(path, &have)) {
    FAILF("cannot read fixture %s", path);
    return 1;
  }
  if (have != want) {
    size_t off = 0;
    size_t lim = have.size() < want.size() ? have.size() : want.size();
    while (off < lim && have[off] == want[off]) ++off;
    size_t line = 1;
    for (size_t i = 0; i < off; ++i)
      if (want[i] == '\n') ++line;
    FAILF("fixture differs at byte offset %zu, line %zu (fixture %zu bytes, rendering %zu bytes)",
          off, line, have.size(), want.size());
    return 1;
  }
  printf("builtin-tables-golden: %zu tables, %llu slots, fixture matches\n",
         (size_t)builtin_pattern_count, (unsigned long long)total);
  return 0;
}
