// test/test_exec_stored.cpp - StoredDir (cycle 17, plan 17 §5.6, §8.2). Hooks are fakes that record
// every call; the directory under test is the production code.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "StoredDir.h"

using namespace app;
using namespace app_exec;

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct Fake {
  std::vector<std::string> disk;      // names the next scan returns (in this order)
  bool more = false;
  bool save_ok = true, rm_ok = true;
  uint32_t table_seq = 7;
  int list_calls = 0, save_calls = 0, rm_calls = 0, pub_calls = 0;
  size_t last_max = 0, last_visit = 0;
  std::string last_save_name, last_save_src, last_rm_name;
  StoredList last_pub{};
};
#define F(c) static_cast<Fake*>(c)

static StoredDirHooks hooks(Fake* f) {
  StoredDirHooks h{};
  h.ctx = f;
  h.list = [](void* c, char names[][kKeyBufLen], size_t max, size_t visit, bool* more) -> size_t {
    Fake* f = F(c);
    ++f->list_calls; f->last_max = max; f->last_visit = visit;
    size_t n = 0;
    for (const std::string& s : f->disk) {
      if (n >= max) break;
      snprintf(names[n++], kKeyBufLen, "%s", s.c_str());
    }
    *more = f->more;
    return n;
  };
  h.save = [](void* c, const char* n, const char* s) { Fake* f = F(c); ++f->save_calls; f->last_save_name = n; f->last_save_src = s; return f->save_ok; };
  h.remove = [](void* c, const char* n) { Fake* f = F(c); ++f->rm_calls; f->last_rm_name = n; return f->rm_ok; };
  h.tableSeq = [](void* c) { return F(c)->table_seq; };
  h.publish = [](void* c, const StoredList& l) { Fake* f = F(c); ++f->pub_calls; f->last_pub = l; };
  return h;
}

static std::string names(const StoredList& l) {
  std::string s;
  for (int i = 0; i < l.count; ++i) { if (i) s += ","; s += l.name[i]; }
  return s;
}

int main() {
  // init
  { Fake f; StoredDir d; storedDirInit(&d, hooks(&f));
    CHECK(d.dirty); CHECK(d.list.count == 0 && d.list.active == -1); CHECK(d.active_name[0] == 0);
    CHECK(f.list_calls == 0 && f.pub_calls == 0); }

  // first sync lists and publishes once; a second does nothing (I12)
  { Fake f; f.disk = {"zeta", "alpha", "mid"}; StoredDir d; storedDirInit(&d, hooks(&f));
    CHECK(storedSync(&d)); CHECK(f.list_calls == 1 && f.pub_calls == 1);
    CHECK(f.last_max == kStoredMax); CHECK(f.last_visit == kStoredVisitMax); CHECK(kStoredVisitMax == 64);
    CHECK(names(f.last_pub) == "alpha,mid,zeta"); CHECK(f.last_pub.active == -1 && f.last_pub.full == 0);
    CHECK(!d.dirty);
    const uint32_t s1 = f.last_pub.seq;
    CHECK(!storedSync(&d)); CHECK(!storedSync(&d)); CHECK(f.list_calls == 1 && f.pub_calls == 1);
    CHECK(f.last_pub.seq == s1);
    // the published list is also the directory's own
    CHECK(d.list.seq == s1 && d.list.count == 3); }

  // full follows more
  { Fake f; f.disk = {"a"}; f.more = true; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    CHECK(f.last_pub.full == 1); }

  // a successful save marks dirty and rescans once; src and name reach the hook
  { Fake f; f.disk = {"a"}; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    CHECK(storedSave(&d, "b", "SRC")); CHECK(f.save_calls == 1 && f.last_save_name == "b" && f.last_save_src == "SRC");
    CHECK(d.dirty); f.disk = {"a", "b"};
    CHECK(storedSync(&d)); CHECK(f.list_calls == 2 && f.pub_calls == 2 && names(f.last_pub) == "a,b");
    CHECK(!storedSync(&d)); CHECK(f.list_calls == 2); }

  // a FAILED save and a FAILED remove also set dirty and return false
  { Fake f; f.disk = {"a"}; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    f.save_ok = false; CHECK(!storedSave(&d, "b", "x")); CHECK(d.dirty);
    CHECK(storedSync(&d)); CHECK(f.list_calls == 2);
    f.rm_ok = false; CHECK(!storedRemove(&d, "a")); CHECK(d.dirty); CHECK(f.rm_calls == 1 && f.last_rm_name == "a");
    CHECK(storedSync(&d)); CHECK(f.list_calls == 3);
    f.rm_ok = true; CHECK(storedRemove(&d, "a")); CHECK(d.dirty); CHECK(storedSync(&d)); CHECK(f.list_calls == 4); }

  // storedMarkLoaded sets active and publishes
  { Fake f; f.disk = {"a", "b", "c"}; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    const uint32_t s0 = f.last_pub.seq; const int p0 = f.pub_calls;
    f.table_seq = 9; storedMarkLoaded(&d, "b");
    CHECK(f.pub_calls == p0 + 1); CHECK(f.last_pub.active == 1); CHECK(f.last_pub.seq != s0);
    CHECK(!strcmp(d.active_name, "b")); CHECK(d.active_seq == 9);
    // unchanged table seq: nothing
    CHECK(!storedSync(&d)); CHECK(f.pub_calls == p0 + 1);
    // a changed tableSeq clears it once
    f.table_seq = 10; CHECK(storedSync(&d)); CHECK(f.pub_calls == p0 + 2); CHECK(f.last_pub.active == -1); CHECK(d.active_name[0] == 0);
    CHECK(!storedSync(&d)); CHECK(f.pub_calls == p0 + 2);
    CHECK(f.list_calls == 1); }   // clearing needs no scan

  // ignored names
  { Fake f; f.disk = {"a"}; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    const int p0 = f.pub_calls;
    storedMarkLoaded(&d, nullptr); storedMarkLoaded(&d, "");
    std::string longname(kKeyBufLen, 'x'); storedMarkLoaded(&d, longname.c_str());
    CHECK(f.pub_calls == p0); CHECK(d.active_name[0] == 0);
    std::string ok63(kKeyBufLen - 1, 'y'); storedMarkLoaded(&d, ok63.c_str());
    CHECK(f.pub_calls == p0 + 1 && ok63 == d.active_name); }

  // a save or a remove of the active name clears the marker (and the next sync publishes active = -1)
  for (int which = 0; which < 2; ++which) {
    Fake f; f.disk = {"a", "b"}; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    storedMarkLoaded(&d, "b"); CHECK(f.last_pub.active == 1);
    if (which == 0) CHECK(storedSave(&d, "b", "new")); else CHECK(storedRemove(&d, "b"));
    CHECK(d.active_name[0] == 0);
    if (which == 1) f.disk = {"a"};
    CHECK(storedSync(&d)); CHECK(f.last_pub.active == -1);
  }
  // a save under another name keeps the marker
  { Fake f; f.disk = {"a", "b"}; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    storedMarkLoaded(&d, "b"); CHECK(storedSave(&d, "a", "x")); CHECK(!strcmp(d.active_name, "b")); }

  // a rescan keeps the marker by name, also when the position moves
  { Fake f; f.disk = {"b", "c"}; StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    storedMarkLoaded(&d, "c"); CHECK(f.last_pub.active == 1);
    CHECK(storedSave(&d, "a", "x")); f.disk = {"b", "c", "a"};
    CHECK(storedSync(&d)); CHECK(names(f.last_pub) == "a,b,c" && f.last_pub.active == 2); }

  // more set, the active name is not among the 16 scanned: kept in the list, sorted, full = 1
  { Fake f; for (int i = 0; i < 16; ++i) { char b[16]; snprintf(b, sizeof b, "f%02d", i + 1); f.disk.push_back(b); }
    f.more = true;
    StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    CHECK(f.last_pub.count == 16 && f.last_pub.full == 1);
    storedMarkLoaded(&d, "f99");                 // not a scanned name
    CHECK(f.last_pub.active == -1);              // a plain mark does not invent a row
    CHECK(storedSave(&d, "f50", "x")); CHECK(d.dirty);
    CHECK(storedSync(&d));
    CHECK(f.last_pub.count == 16 && f.last_pub.full == 1);
    const int a = storedFind(&f.last_pub, "f99");
    CHECK(a == 15 && f.last_pub.active == a);
    CHECK(storedFind(&f.last_pub, "f16") == -1);  // the last scanned row made room
    for (int i = 1; i < f.last_pub.count; ++i) CHECK(strcmp(f.last_pub.name[i - 1], f.last_pub.name[i]) < 0);
  }
  // same, active name sorts into the middle
  { Fake f; for (int i = 0; i < 16; ++i) { char b[16]; snprintf(b, sizeof b, "f%02d", 2 * i + 10); f.disk.push_back(b); }
    f.more = true;
    StoredDir d; storedDirInit(&d, hooks(&f)); (void)storedSync(&d);
    storedMarkLoaded(&d, "f11"); CHECK(storedSave(&d, "zz", "x")); CHECK(!strcmp(d.active_name, "f11"));
    CHECK(storedSync(&d));
    const int a = storedFind(&f.last_pub, "f11");
    CHECK(a == 1 && f.last_pub.active == 1 && f.last_pub.full == 1);
    for (int i = 1; i < f.last_pub.count; ++i) CHECK(strcmp(f.last_pub.name[i - 1], f.last_pub.name[i]) < 0); }

  // publish count per step: one per changing step
  { Fake f; f.disk = {"a"}; StoredDir d; storedDirInit(&d, hooks(&f));
    CHECK(f.pub_calls == 0); (void)storedSync(&d); CHECK(f.pub_calls == 1);
    storedMarkLoaded(&d, "a"); CHECK(f.pub_calls == 2);
    (void)storedSave(&d, "a", "x"); CHECK(f.pub_calls == 2);   // the save itself publishes nothing
    (void)storedSync(&d); CHECK(f.pub_calls == 3);
    // dirty and a changed table seq in one sync: one publish
    storedMarkLoaded(&d, "a"); const int p = f.pub_calls; (void)storedSave(&d, "b", "y"); f.table_seq += 1;
    CHECK(storedSync(&d)); CHECK(f.pub_calls == p + 1); CHECK(f.last_pub.active == -1); }

  printf("checks=%d fail=%d\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
