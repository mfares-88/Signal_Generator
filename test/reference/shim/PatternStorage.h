// test/reference/shim/PatternStorage.h - host stand-in over an in-memory store (ref_world.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace PatternStorage {
static constexpr size_t MAX_KEY_LEN = 63;
static constexpr size_t KEY_BUFLEN  = 64;
bool loadDsl(const char* key, char* buf, size_t buflen);
bool deletePattern(const char* key);
}  // namespace PatternStorage
