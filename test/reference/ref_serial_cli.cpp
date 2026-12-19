// test/reference/ref_serial_cli.cpp - wrapper around the frozen serial_cli.cpp (1659031).
// System headers first, then the mapping of malloc/free/sscanf/strtol to the test functions of
// ref_shims.h (the target's 32-bit number rules, plan 15 §6.10), then the frozen text unchanged.
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Arduino.h"
#include "ref_shims.h"

#define malloc ref_malloc
#define free ref_free
#define sscanf ref_sscanf
#define strtol ref_strtol

#include "serial_cli.cpp"

int refSerialLegacyIdx() { return s_current_legacy_idx; }
void refSerialReset() {
  s_current_legacy_idx = 0;
  serialCliBegin();
}
