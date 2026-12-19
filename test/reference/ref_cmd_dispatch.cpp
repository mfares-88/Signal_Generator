// test/reference/ref_cmd_dispatch.cpp - wrapper around the frozen cmd_dispatch.cpp (1659031).
// See ref_serial_cli.cpp for the mapping.
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ref_shims.h"

#define malloc ref_malloc
#define free ref_free
#define sscanf ref_sscanf
#define strtol ref_strtol

#include "cmd_dispatch.cpp"
