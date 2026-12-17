// sig_json_fixture.h - reads contracts/fixtures/profile_json/profile_json.json without a JSON
// library (cycle 18, G2a). One row per line; each key is found by the flat scanner of
// sig_test_util.h. Hex fields are decoded to bytes.
#pragma once
#include <stdint.h>
#include <stdio.h>

#include <fstream>
#include <string>
#include <vector>

#include "sig_test_util.h"

namespace sigjson {

struct Row {
  std::string section, name, status_name;
  std::vector<uint8_t> json, record;
  int status = -1;
};

inline int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

inline bool hexDecode(const std::string& h, std::vector<uint8_t>* out) {
  out->clear();
  if (h.size() % 2 != 0) return false;
  for (size_t i = 0; i < h.size(); i += 2) {
    const int a = hexVal(h[i]), b = hexVal(h[i + 1]);
    if (a < 0 || b < 0) return false;
    out->push_back(uint8_t(a * 16 + b));
  }
  return true;
}

// False when the file cannot be read or a row is malformed.
inline bool loadRows(const char* path, std::vector<Row>* rows) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::string line;
  while (std::getline(f, line)) {
    if (line.find("{\"section\": \"") == std::string::npos) continue;
    Row r;
    std::string hex;
    long long v = 0;
    if (!sigtest::lineString(line, "section", &r.section)) return false;
    if (!sigtest::lineString(line, "name", &r.name)) return false;
    if (sigtest::lineString(line, "json_hex", &hex) && !hexDecode(hex, &r.json)) return false;
    if (sigtest::lineString(line, "record_hex", &hex) && !hexDecode(hex, &r.record)) return false;
    if (sigtest::lineInt(line, "status", &v)) r.status = int(v);
    sigtest::lineString(line, "status_name", &r.status_name);
    rows->push_back(r);
  }
  return true;
}

}  // namespace sigjson
