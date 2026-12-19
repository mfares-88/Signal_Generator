// test_app_state.cpp - core/app_core/AppState.{h,cpp} (cycle 15, plan 15 §6.2, §6.10; M23-M25).
// Written in G1; red until G2 lands AppState.cpp. Built with ASan/UBSan: the structs are allocated
// with malloc at their exact size, so a write past pattern_key or loopback_error is an ASan error.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <type_traits>

#include "app_core/AppState.h"
#include "sig_test_util.h"

using namespace app;

static_assert(sizeof(AppState) == 100, "AppState size is part of the contract");
static_assert(sizeof(AppNotes) == 228, "AppNotes size is part of the contract");
static_assert(std::is_trivially_copyable<AppState>::value, "copied whole");
static_assert(std::is_trivially_copyable<AppNotes>::value, "copied whole");
static_assert(kKeyBufLen == 64 && kDslErrorLen == 128 && kLoopbackErrorLen == 96, "buffer sizes");

static AppState* newState() { return static_cast<AppState*>(malloc(sizeof(AppState))); }
static AppNotes* newNotes() { return static_cast<AppNotes*>(malloc(sizeof(AppNotes))); }

static void testSizes() {
  CHECK_EQ(sizeof(AppState), 100);
  CHECK_EQ(sizeof(AppNotes), 228);
}

static void testInit() {
  AppState* s = newState();
  memset(s, 0xAB, sizeof *s);
  stateInit(s);
  CHECK_EQ(s->generation, 0);
  CHECK_EQ(s->base_rpm, 0);
  CHECK_EQ(s->sweep_interval_us, 0);
  CHECK_EQ(s->stall_count, 0);
  CHECK_EQ(s->drop_count, 0);
  CHECK_EQ(s->notes_generation, 0);
  CHECK_EQ(s->sweep_low_rpm, 0);
  CHECK_EQ(s->sweep_high_rpm, 0);
  CHECK_EQ(s->pattern_degrees, 0);
  CHECK_EQ(s->sweep_mode, 0);
  CHECK_EQ(s->running, 0);
  CHECK_EQ(s->inverted, 0);
  CHECK_EQ(s->invert_mask, 0);
  CHECK_EQ(s->channel_mask, 0x01);
  CHECK_EQ(s->has_pattern, 0);
  for (size_t i = 0; i < kKeyBufLen; ++i) CHECK_EQ(s->pattern_key[i], 0);
  free(s);
}

static void testSetPattern() {
  AppState* s = newState();
  stateInit(s);
  stateSetPattern(s, "sixty_minus_two", 360, 0x07);
  CHECK_EQ(s->has_pattern, 1);
  CHECK(strcmp(s->pattern_key, "sixty_minus_two") == 0);
  CHECK_EQ(s->pattern_degrees, 360);
  CHECK_EQ(s->channel_mask, 0x07);
  CHECK_EQ(s->generation, 0);                     // only stateCommit changes the generation

  // nullptr key: the pattern has no key; stored as ""
  stateSetPattern(s, nullptr, 720, 0x03);
  CHECK_EQ(s->has_pattern, 1);
  CHECK(strcmp(s->pattern_key, "") == 0);
  CHECK_EQ(s->pattern_degrees, 720);
  CHECK_EQ(s->channel_mask, 0x03);

  // a shorter key after a longer one leaves no tail of the old key
  stateSetPattern(s, "a_long_key_name", 360, 1);
  stateSetPattern(s, "k", 360, 1);
  CHECK(strcmp(s->pattern_key, "k") == 0);
  for (size_t i = 2; i < kKeyBufLen; ++i) CHECK_EQ(s->pattern_key[i], 0);

  // M24: a long key over a garbage-filled key buffer is terminated and leaves no old bytes
  memset(s->pattern_key, 0xAB, sizeof s->pattern_key);
  {
    const std::string k100(100, 'd');
    stateSetPattern(s, k100.c_str(), 360, 1);
    CHECK_EQ(strlen(s->pattern_key), 63);
    CHECK_EQ(s->pattern_key[63], 0);
    memset(s->pattern_key, 0xAB, sizeof s->pattern_key);
    stateSetPattern(s, "ab", 360, 1);
    CHECK(strcmp(s->pattern_key, "ab") == 0);
    for (size_t i = 3; i < kKeyBufLen; ++i) CHECK_EQ(s->pattern_key[i], 0);
  }
  // 63 characters fit; 64 and more are cut to 63 and terminated (M24)
  const std::string k63(63, 'a'), k64(64, 'b'), k200(200, 'c');
  stateSetPattern(s, k63.c_str(), 360, 1);
  CHECK(strcmp(s->pattern_key, k63.c_str()) == 0);
  stateSetPattern(s, k64.c_str(), 360, 1);
  CHECK_EQ(strlen(s->pattern_key), 63);
  CHECK(strncmp(s->pattern_key, k64.c_str(), 63) == 0);
  CHECK_EQ(s->pattern_key[63], 0);
  stateSetPattern(s, k200.c_str(), 360, 1);        // pattern_key is the last field: ASan sees an overrun
  CHECK_EQ(strlen(s->pattern_key), 63);
  CHECK_EQ(s->pattern_key[63], 0);
  free(s);
}

static void testClearPattern() {
  AppState* s = newState();
  stateInit(s);
  stateSetPattern(s, "sixty_minus_two", 720, 0x07);
  stateClearPattern(s);
  CHECK_EQ(s->has_pattern, 0);
  CHECK(strcmp(s->pattern_key, "") == 0);
  CHECK_EQ(s->pattern_degrees, 0);
  CHECK_EQ(s->channel_mask, 0x01);                 // M23: not 0
  free(s);
}

static void testInvert() {
  AppState* s = newState();
  stateInit(s);
  stateSetInvert(s, 0x05);
  CHECK_EQ(s->invert_mask, 0x05);
  CHECK_EQ(s->inverted, 1);
  stateSetInvert(s, 0x04);
  CHECK_EQ(s->invert_mask, 0x04);
  CHECK_EQ(s->inverted, 0);
  stateSetInvert(s, 0xFF);
  CHECK_EQ(s->inverted, 1);
  stateSetInvert(s, 0);
  CHECK_EQ(s->invert_mask, 0);
  CHECK_EQ(s->inverted, 0);
  free(s);
}

static void testCommit() {
  AppState* s = newState();
  stateInit(s);
  s->base_rpm = 1234;
  stateCommit(s);
  CHECK_EQ(s->generation, 1);
  CHECK_EQ(s->base_rpm, 1234);                     // nothing else changes
  stateCommit(s);
  CHECK_EQ(s->generation, 2);
  s->generation = 0xFFFFFFFFu;
  stateCommit(s);
  CHECK_EQ(s->generation, 0);                      // wraps
  free(s);
}

static void testNotes() {
  AppNotes* n = newNotes();
  memset(n, 0xAB, sizeof *n);
  notesInit(n);
  CHECK_EQ(n->generation, 0);
  for (size_t i = 0; i < kDslErrorLen; ++i) CHECK_EQ(n->dsl_error[i], 0);
  for (size_t i = 0; i < kLoopbackErrorLen; ++i) CHECK_EQ(n->loopback_error[i], 0);

  // DSL error: +1 on every call, also for the same text and for a clear
  notesSetDslError(n, "line 3: bad token");
  CHECK(strcmp(n->dsl_error, "line 3: bad token") == 0);
  CHECK_EQ(n->generation, 1);
  notesSetDslError(n, "line 3: bad token");
  CHECK_EQ(n->generation, 2);
  notesSetDslError(n, "");
  CHECK(strcmp(n->dsl_error, "") == 0);
  CHECK_EQ(n->generation, 3);
  notesSetDslError(n, "x");
  notesSetDslError(n, nullptr);
  CHECK(strcmp(n->dsl_error, "") == 0);
  CHECK_EQ(n->generation, 5);
  // a shorter text leaves no tail
  notesSetDslError(n, "a longer message");
  notesSetDslError(n, "ab");
  for (size_t i = 3; i < kDslErrorLen; ++i) CHECK_EQ(n->dsl_error[i], 0);
  // 127 characters fit; more are cut to 127
  const std::string e127(127, 'e'), e300(300, 'f');
  notesSetDslError(n, e127.c_str());
  CHECK(strcmp(n->dsl_error, e127.c_str()) == 0);
  notesSetDslError(n, e300.c_str());
  CHECK_EQ(strlen(n->dsl_error), 127);
  CHECK_EQ(n->dsl_error[127], 0);

  // loopback error: sticky; +1 only when the stored text changed
  notesInit(n);
  notesSetLoopbackError(n, "no edges seen");
  CHECK(strcmp(n->loopback_error, "no edges seen") == 0);
  CHECK_EQ(n->generation, 1);
  notesSetLoopbackError(n, "no edges seen");        // same text: unchanged
  CHECK_EQ(n->generation, 1);
  notesSetLoopbackError(n, "");                      // M25: an empty text does not clear
  CHECK(strcmp(n->loopback_error, "no edges seen") == 0);
  CHECK_EQ(n->generation, 1);
  notesSetLoopbackError(n, nullptr);
  CHECK(strcmp(n->loopback_error, "no edges seen") == 0);
  CHECK_EQ(n->generation, 1);
  notesSetLoopbackError(n, "edges late");
  CHECK(strcmp(n->loopback_error, "edges late") == 0);
  CHECK_EQ(n->generation, 2);
  notesSetLoopbackError(n, "ab");
  for (size_t i = 3; i < kLoopbackErrorLen; ++i) CHECK_EQ(n->loopback_error[i], 0);
  const std::string l95(95, 'l'), l300(300, 'm');
  notesSetLoopbackError(n, l95.c_str());
  CHECK(strcmp(n->loopback_error, l95.c_str()) == 0);
  const uint32_t g = n->generation;
  notesSetLoopbackError(n, l300.c_str());            // loopback_error is the last field: ASan sees an overrun
  CHECK_EQ(strlen(n->loopback_error), 95);
  CHECK_EQ(n->loopback_error[95], 0);
  CHECK_EQ(n->generation, g + 1);
  // the cut text compared with the stored text: the same long text again changes nothing
  notesSetLoopbackError(n, l300.c_str());
  CHECK_EQ(n->generation, g + 1);

  // the two texts do not touch each other
  notesInit(n);
  notesSetDslError(n, "dsl");
  notesSetLoopbackError(n, "loop");
  CHECK(strcmp(n->dsl_error, "dsl") == 0);
  CHECK(strcmp(n->loopback_error, "loop") == 0);
  CHECK_EQ(n->generation, 2);
  free(n);
}

static void testTableSeqNext() {
  CHECK_EQ(tableSeqNext(0), 1);
  CHECK_EQ(tableSeqNext(1), 2);
  CHECK_EQ(tableSeqNext(5), 6);
  CHECK_EQ(tableSeqNext(0xFFFFFFFEu), 0xFFFFFFFFu);
  CHECK_EQ(tableSeqNext(0xFFFFFFFFu), 1);   // wraps past 0: seq is never 0 once published
  uint32_t s = 0xFFFFFFF0u;
  for (int i = 0; i < 64; ++i) { s = tableSeqNext(s); CHECK(s != 0); }
}

static void testLiveAndTableInfoShapes() {
  CHECK_EQ(sizeof(Live), 12);
  CHECK_EQ(sizeof(TableInfo), 12);
  TableInfo t = {};
  CHECK_EQ(t.valid, 0);
  CHECK_EQ(t.seq, 0);
}

int main() {
  testSizes();
  testInit();
  testSetPattern();
  testClearPattern();
  testInvert();
  testCommit();
  testNotes();
  testTableSeqNext();
  testLiveAndTableInfoShapes();
  return sigtest::finish("test_app_state");
}
