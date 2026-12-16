// test_app_stored.cpp - core/app_core/Stored.{h,cpp} (cycle 17, plan 17 section 5.2 and 8.2). Built with ASan:
// lists are heap-allocated exactly sized so an overrun of name[] is seen.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "app_core/Stored.h"
#include "sig_test_util.h"

using namespace app;

static StoredList* newList() { return (StoredList*)malloc(sizeof(StoredList)); }

static void put(StoredList* l, size_t i, const char* s) {
  strncpy(l->name[i], s, kKeyBufLen - 1);
  l->name[i][kKeyBufLen - 1] = '\0';
}

static void testSizes() {
  CHECK_EQ(kStoredMax, 16);
  CHECK_EQ(sizeof(StoredList), 1032);
}

static void testInit() {
  StoredList* l = newList();
  memset(l, 0xAB, sizeof *l);
  storedInit(l);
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
  StoredList* l = newList();
  storedInit(l);
  put(l, 0, "a");
  l->count = 1; l->active = 0; l->full = 1;
  storedBegin(l);
  CHECK_EQ(l->count, 0);
  CHECK_EQ(l->active, -1);
  CHECK_EQ(l->full, 0);
  CHECK_EQ(l->seq, 1);
  l->seq = 0xFFFFFFFFu;
  storedBegin(l);
  CHECK_EQ(l->seq, 0);   // wraps
  free(l);
}

static void testAdoptSortDedupEmpty() {
  StoredList* l = newList();
  storedInit(l);
  storedBegin(l);
  put(l, 0, "zeta"); put(l, 1, ""); put(l, 2, "alpha"); put(l, 3, "zeta"); put(l, 4, "Beta");
  put(l, 5, "alpha");
  storedAdopt(l, 6, false);
  CHECK_EQ(l->count, 3);
  CHECK_EQ(l->full, 0);
  CHECK_EQ(strcmp(l->name[0], "Beta"), 0);    // byte order: upper case before lower
  CHECK_EQ(strcmp(l->name[1], "alpha"), 0);
  CHECK_EQ(strcmp(l->name[2], "zeta"), 0);
  free(l);
}

static void testAdoptFullAndClamp() {
  StoredList* l = newList();
  storedInit(l);
  storedBegin(l);
  for (size_t i = 0; i < kStoredMax; ++i) {
    char b[8]; snprintf(b, sizeof b, "n%02d", (int)(kStoredMax - i));
    put(l, i, b);
  }
  storedAdopt(l, kStoredMax + 40, true);   // n above the capacity is clamped
  CHECK_EQ(l->count, kStoredMax);
  CHECK_EQ(l->full, 1);
  CHECK_EQ(strcmp(l->name[0], "n01"), 0);
  CHECK_EQ(strcmp(l->name[kStoredMax - 1], "n16"), 0);
  storedBegin(l);
  storedAdopt(l, 0, false);
  CHECK_EQ(l->count, 0);
  CHECK_EQ(l->full, 0);
  free(l);
}

static void testFindAndActive() {
  StoredList* l = newList();
  storedInit(l);
  storedBegin(l);
  std::string n63(63, 'x'), n64(64, 'x');
  put(l, 0, "b"); put(l, 1, "a"); put(l, 2, n63.c_str());
  storedAdopt(l, 3, false);   // a, b, xxx...
  CHECK_EQ(storedFind(l, "a"), 0);
  CHECK_EQ(storedFind(l, "b"), 1);
  CHECK_EQ(storedFind(l, n63.c_str()), 2);
  CHECK_EQ(storedFind(l, n64.c_str()), -1);   // 64 characters never matches a stored 63
  CHECK_EQ(storedFind(l, "c"), -1);
  CHECK_EQ(storedFind(l, ""), -1);
  CHECK_EQ(storedFind(l, nullptr), -1);
  storedSetActive(l, "b");
  CHECK_EQ(l->active, 1);
  storedSetActive(l, n63.c_str());
  CHECK_EQ(l->active, 2);
  storedSetActive(l, nullptr);
  CHECK_EQ(l->active, -1);
  storedSetActive(l, "b");
  storedSetActive(l, "");
  CHECK_EQ(l->active, -1);
  storedSetActive(l, "b");
  storedSetActive(l, "nope");
  CHECK_EQ(l->active, -1);
  free(l);
}

int main() {
  testSizes();
  testInit();
  testBegin();
  testAdoptSortDedupEmpty();
  testAdoptFullAndClamp();
  testFindAndActive();
  return sigtest::finish("test_app_stored");
}
