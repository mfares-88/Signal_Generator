// test/reference/shim/NvsStore.h - host stand-in: only what the frozen serial_cli.cpp calls.
// The frozen text declares g_rpm and g_pattern_key itself; ref_world.cpp defines them.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace NvsStore {
static constexpr size_t PATTERN_KEY_BUFLEN = 64;
void saveAllFromGlobals();
}  // namespace NvsStore
