// core/app_core/AppState.cpp - snapshot helpers (cycle 15, plan 15 s6.2).
#include "app_core/AppState.h"

#include <string.h>

namespace app {

namespace {

// Copies src (may be nullptr) into dst, cut to cap-1; the rest of dst is zeroed.
void copyCut(char* dst, size_t cap, const char* src) {
  size_t n = 0;
  if (src != nullptr) {
    while (src[n] != '\0' && n + 1 < cap) { dst[n] = src[n]; ++n; }
  }
  memset(dst + n, 0, cap - n);   // no tail of an older, longer text
}

}  // namespace

void stateInit(AppState* s) {
  memset(s, 0, sizeof *s);
  s->channel_mask = 0x01;
}

void stateSetPattern(AppState* s, const char* key, uint16_t degrees, uint8_t channel_mask) {
  s->has_pattern = 1;
  s->pattern_degrees = degrees;
  s->channel_mask = channel_mask;
  copyCut(s->pattern_key, kKeyBufLen, key);
}

void stateClearPattern(AppState* s) {
  s->has_pattern = 0;
  s->pattern_key[0] = '\0';
  s->pattern_degrees = 0;
  s->channel_mask = 0x01;
}

void stateSetInvert(AppState* s, uint8_t mask) {
  s->invert_mask = mask;
  s->inverted = (uint8_t)(mask & 1u);
}

void stateCommit(AppState* s) { s->generation = s->generation + 1u; }

uint32_t tableSeqNext(uint32_t seq) {
  const uint32_t n = seq + 1u;
  return n == 0u ? 1u : n;
}

void notesInit(AppNotes* n) { memset(n, 0, sizeof *n); }

void notesSetDslError(AppNotes* n, const char* msg) {
  copyCut(n->dsl_error, kDslErrorLen, msg);
  n->generation = n->generation + 1u;
}

void notesSetLoopbackError(AppNotes* n, const char* msg) {
  if (msg == nullptr || msg[0] == '\0') return;
  char tmp[kLoopbackErrorLen];
  copyCut(tmp, sizeof tmp, msg);
  if (strcmp(tmp, n->loopback_error) == 0) return;
  memcpy(n->loopback_error, tmp, sizeof tmp);
  n->generation = n->generation + 1u;
}

}  // namespace app
