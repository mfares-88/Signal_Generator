// platform/esp/arduino_compat/LittleFS.h - the closed compatibility table of plan 21 §6.4 (D3).
// See Arduino.h in this directory for the rules. Bodies: platform/esp/sg_platform/compat.cpp.
#pragma once

#include <stddef.h>

// BEGIN SgCompatLittleFS
class SgCompatLittleFS {
 public:
  const char* mountpoint();  // COMPAT:lib/link_fw/store_fw.cpp
  size_t totalBytes();  // COMPAT:lib/link_fw/store_fw.cpp
  size_t usedBytes();  // COMPAT:lib/link_fw/store_fw.cpp
};
// END SgCompatLittleFS
extern SgCompatLittleFS LittleFS;
