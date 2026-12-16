// test_app_saved.cpp - core/app_core/Saved.cpp (cycle 16, plan 16 §6.4, §6.11). Built with ASan:
// lists are heap-allocated exactly sized so an overrun of entry[] or key[] is seen.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "app_core/Saved.h"
#include "sig_test_util.h"

using namespace app;

static SavedList* newList() { return (SavedList*)malloc(sizeof(SavedList)); }

static void testSizes() {
  CHECK_EQ(kSavedMax, 16);
  CHECK_EQ(sizeof(SavedEntry), 70);
  CHECK_EQ(sizeof(SavedList), 1128);
}

static void testInit() {
  SavedList* l = newList();
  memset(l, 0xAB, sizeof *l);
  savedInit(l);
  CHECK_EQ(l->seq, 0);
  CHECK_EQ(l->count, 0);
  CHECK_EQ(l->active, -1);
  const unsigned char* p = (const unsigned char*)l;
  size_t nonzero = 0;
  for (size_t i = 0; i < sizeof *l; ++i) nonzero += (p[i] != 0);
  CHECK_EQ(nonzero, 1);   // active == -1 is the only non-zero byte
  free(l);
}

static void testBegin() {
  SavedList* l = newList();
  savedInit(l);
  CHECK(savedAdd(l, "a", 8, 720, 0x03));
  savedSetActive(l, "a");
  CHECK_EQ(l->active, 0);
  savedBegin(l);
  CHECK_EQ(l->count, 0);
  CHECK_EQ(l->active, -1);
  CHECK_EQ(l->seq, 1);
  savedBegin(l);
  CHECK_EQ(l->seq, 2);
  l->seq = 0xFFFFFFFFu;
  savedBegin(l);
  CHECK_EQ(l->seq, 0);   // wraps; the bus, not this list, skips 0 for tables
  free(l);
}

static void testAddFillsAndStoresFields() {
  SavedList* l = newList();
  savedInit(l);
  CHECK(savedAdd(l, "first", 36, 720, 0x07));
  CHECK_EQ(l->count, 1);
  CHECK(strcmp(l->entry[0].key, "first") == 0);
  CHECK_EQ(l->entry[0].slot_count, 36);
  CHECK_EQ(l->entry[0].degrees, 720);
  CHECK_EQ(l->entry[0].channel_mask, 0x07);
  CHECK_EQ(l->entry[0].reserved, 0);
  for (size_t i = 1; i < kSavedMax; ++i) {
    char k[16];
    snprintf(k, sizeof k, "k%zu", i);
    CHECK(savedAdd(l, k, (uint16_t)i, 360, 1));
  }
  CHECK_EQ(l->count, 16);
  CHECK(!savedAdd(l, "overflow", 1, 1, 1));   // full
  CHECK_EQ(l->count, 16);
  CHECK_EQ(savedFind(l, "overflow"), -1);
  CHECK(strcmp(l->entry[15].key, "k15") == 0);
  free(l);
}

static void testKeyLength() {
  SavedList* l = newList();
  savedInit(l);
  const std::string k63(63, 'x'), k64(64, 'y'), k200(200, 'z');
  CHECK(savedAdd(l, k63.c_str(), 1, 1, 1));            // fits with its terminator
  CHECK_EQ(strlen(l->entry[0].key), 63);
  CHECK(!savedAdd(l, k64.c_str(), 1, 1, 1));           // never cut
  CHECK(!savedAdd(l, k200.c_str(), 1, 1, 1));
  CHECK_EQ(l->count, 1);
  CHECK_EQ(savedFind(l, k63.c_str()), 0);
  CHECK_EQ(savedFind(l, k64.c_str()), -1);
  free(l);
}

static void testRefusals() {
  SavedList* l = newList();
  savedInit(l);
  CHECK(!savedAdd(l, nullptr, 1, 1, 1));
  CHECK(!savedAdd(l, "", 1, 1, 1));
  CHECK_EQ(l->count, 0);
  CHECK(savedAdd(l, "dup", 1, 1, 1));
  CHECK(!savedAdd(l, "dup", 2, 2, 2));                 // duplicate: nothing stored
  CHECK_EQ(l->count, 1);
  CHECK_EQ(l->entry[0].slot_count, 1);
  CHECK_EQ(l->entry[0].degrees, 1);
  free(l);
}

static void testFind() {
  SavedList* l = newList();
  savedInit(l);
  CHECK(savedAdd(l, "abc", 1, 1, 1));
  CHECK(savedAdd(l, "abcd", 1, 1, 1));
  CHECK_EQ(savedFind(l, "abc"), 0);
  CHECK_EQ(savedFind(l, "abcd"), 1);
  CHECK_EQ(savedFind(l, "ab"), -1);       // a prefix of a key is not the key
  CHECK_EQ(savedFind(l, "abcde"), -1);    // a key is not a prefix of the text
  CHECK_EQ(savedFind(l, "ABC"), -1);      // exact, case sensitive
  CHECK_EQ(savedFind(l, nullptr), -1);
  CHECK_EQ(savedFind(l, ""), -1);
  free(l);
}

static void testSetActive() {
  SavedList* l = newList();
  savedInit(l);
  CHECK(savedAdd(l, "p", 1, 1, 1));
  CHECK(savedAdd(l, "q", 1, 1, 1));
  savedSetActive(l, "q");
  CHECK_EQ(l->active, 1);
  savedSetActive(l, "p");
  CHECK_EQ(l->active, 0);
  savedSetActive(l, "absent");
  CHECK_EQ(l->active, -1);
  savedSetActive(l, "q");
  savedSetActive(l, nullptr);
  CHECK_EQ(l->active, -1);
  savedSetActive(l, "q");
  savedSetActive(l, "");
  CHECK_EQ(l->active, -1);
  free(l);
}

int main() {
  testSizes();
  testInit();
  testBegin();
  testAddFillsAndStoresFields();
  testKeyLength();
  testRefusals();
  testFind();
  testSetActive();
  return sigtest::finish("test_app_saved");
}
