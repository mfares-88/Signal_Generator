// test_sig_edit_session.cpp - the editing session: snapshot history, undo and redo, and the
// finished-drag gestures (plan 18, G2b). Every `drags` and `sessions` row of the fixture;
// the history against a plain model over generated steps; the strong guarantee for refusals.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "sig_edit/Session.h"
#include "sig_edit/Tool.h"
#include "sig_edit_fixture.h"

using namespace sig;
using namespace sig::edit;
using namespace sigtest;

static int g_drags = 0, g_sessions = 0, g_random = 0;
static Profile g_hist[33];
static Session g_s;

static void testInit() {
  Profile h[2];
  Session s;
  CHECK(sessionInit(nullptr, h, 2) == Status::BadArgument);
  CHECK(sessionInit(&s, nullptr, 2) == Status::BadArgument);
  memset(&s, 0x11, sizeof s);
  CHECK(sessionInit(&s, h, 1) == Status::BadArgument);
  CHECK_EQ(s.cap, 0x1111);                          // nothing touched
  CHECK(sessionInit(&s, h, 2) == Status::Ok);
  CHECK_EQ(s.revision, 1);
  CHECK(validateProfile(s.work) == Status::Ok);
  CHECK(!sessionCanUndo(s) && !sessionCanRedo(s));
  CHECK(!sessionUndo(&s) && !sessionRedo(&s));
  CHECK(!sessionUndo(nullptr) && !sessionRedo(nullptr));
  CHECK(sessionLoad(nullptr, s.work) == Status::BadArgument);
  CHECK(sessionDo(nullptr, Op{OpCode::SetPhase, 0, 0, 1, 0, 0, nullptr, 0}) == Status::BadArgument);
  CHECK(sessionDrag(nullptr, ToolId::PaintHigh, Snap::Free, 0, 0, 1, 0) == Status::BadArgument);
  Profile bad = s.work;
  bad.ch[0].teeth = 0;
  CHECK(sessionLoad(&s, bad) == Status::BadTeeth);
  CHECK_EQ(s.revision, 1);
  CHECK(sessionLoad(&s, s.work) == Status::Ok);     // load is a new history of one snapshot
  CHECK_EQ(s.revision, 2);
  CHECK(sessionDo(&s, Op{OpCode::SetPhase, 0, 0, 7, 0, 0, nullptr, 0}) == Status::Ok);
  CHECK_EQ(s.revision, 3);
  CHECK(sessionDo(&s, Op{OpCode::SetPhase, 0, 0, 7, 0, 0, nullptr, 0}) == Status::Ok);   // no change
  CHECK_EQ(s.revision, 3);
  CHECK(sessionDo(&s, Op{OpCode::SetPhase, 0, 0, 70000, 0, 0, nullptr, 0}) == Status::BadArgument);
  CHECK_EQ(s.revision, 3);
  CHECK(sessionCanUndo(s) && !sessionCanRedo(s));
  CHECK(sessionLoad(&s, s.work) == Status::Ok);
  CHECK(!sessionCanUndo(s));                         // New and Open are not undoable
}

static void testDragArgs() {
  Profile h[4];
  Session s;
  CHECK(sessionInit(&s, h, 4) == Status::Ok);
  CHECK(sessionDrag(&s, ToolId::PaintHigh, Snap::Free, 3, 0, 1, 0) == Status::BadArgument);
  CHECK(sessionDrag(&s, ToolId(3), Snap::Free, 0, 0, 1, 0) == Status::BadArgument);
  CHECK(sessionDrag(&s, ToolId::PaintHigh, Snap(4), 0, 0, 1, 0) == Status::BadArgument);
  CHECK(sessionDrag(&s, ToolId::PaintHigh, Snap::Free, 0, 65537, 1, 0) == Status::BadArgument);
  CHECK(sessionDrag(&s, ToolId::PaintHigh, Snap::Free, 0, 1, 65537, 0) == Status::BadArgument);
  CHECK(sessionDrag(&s, ToolId::PaintHigh, Snap::Free, 1, 9, 9, 0) == Status::Ok);   // length 0, disabled
  CHECK(sessionDrag(&s, ToolId::MoveEdge, Snap::Free, 0, 9, 9, 99) == Status::Ok);   // not windows
  CHECK_EQ(s.revision, 1);
}

static void testDragRows(const std::vector<std::string>& lines) {
  for (const std::string& l : lines) {
    std::string sec, name, in, out, sname;
    if (!lineString(l, "section", &sec) || sec != "drags") continue;
    long long tool, snap, ch, down, up, tol, status, can_undo;
    lineString(l, "name", &name); lineString(l, "in", &in); lineString(l, "out", &out);
    lineString(l, "status_name", &sname);
    if (!lineInt(l, "tool", &tool) || !lineInt(l, "snap", &snap) || !lineInt(l, "ch", &ch) ||
        !lineInt(l, "down", &down) || !lineInt(l, "up", &up) || !lineInt(l, "tol", &tol) ||
        !lineInt(l, "status", &status) || !lineInt(l, "can_undo", &can_undo)) { CHECK(!"drag parse"); continue; }
    Profile p;
    if (!profileFromHex(in, &p)) { CHECK(!"drag decode"); continue; }
    CHECK(sessionInit(&g_s, g_hist, 33) == Status::Ok);
    CHECK(sessionLoad(&g_s, p) == Status::Ok);
    CHECK_EQ(g_s.revision, 2);
    const Status st = sessionDrag(&g_s, ToolId(tool), Snap(snap), uint8_t(ch), uint32_t(down), uint32_t(up), uint32_t(tol));
    ++g_drags;
    if (int(st) != status) printf("drag %s: %s want %s\n", name.c_str(), statusName(st), sname.c_str());
    CHECK_EQ(int(st), status);
    CHECK(sname == statusName(st));
    const std::string got = hexOfProfile(g_s.work);
    if (got != out) printf("drag %s: record differs\n", name.c_str());
    CHECK(got == out);
    CHECK_EQ(sessionCanUndo(g_s) ? 1 : 0, can_undo);
  }
}

// `steps` of a sessions row: the text after "steps": [ split at {"do": .
static void testSessionRows(const std::vector<std::string>& lines) {
  for (const std::string& l : lines) {
    std::string sec, name, in;
    if (!lineString(l, "section", &sec) || sec != "sessions") continue;
    lineString(l, "name", &name);
    lineString(l, "in", &in);
    Profile p;
    if (!profileFromHex(in, &p)) { CHECK(!"session decode"); continue; }
    CHECK(sessionInit(&g_s, g_hist, 33) == Status::Ok);
    CHECK(sessionLoad(&g_s, p) == Status::Ok);
    CHECK_EQ(g_s.revision, 2);
    ++g_sessions;
    size_t at = l.find("\"steps\": [");
    int stepNo = 0;
    while ((at = l.find("{\"do\": ", at)) != std::string::npos) {
      const size_t next = l.find("{\"do\": ", at + 1);
      const std::string st = l.substr(at, next == std::string::npos ? std::string::npos : next - at);
      at = next == std::string::npos ? l.size() : next;
      std::string what, text_hex, rec;
      long long code, ch, index, a, b, c, status, ok, cu, cr, rev;
      lineString(st, "do", &what); lineString(st, "text_hex", &text_hex); lineString(st, "rec", &rec);
      if (!lineInt(st, "code", &code) || !lineInt(st, "ch", &ch) || !lineInt(st, "index", &index) ||
          !lineInt(st, "a", &a) || !lineInt(st, "b", &b) || !lineInt(st, "c", &c) ||
          !lineInt(st, "status", &status) || !lineInt(st, "ok", &ok) || !lineInt(st, "can_undo", &cu) ||
          !lineInt(st, "can_redo", &cr) || !lineInt(st, "revision", &rev)) { CHECK(!"step parse"); break; }
      std::vector<uint8_t> text;
      CHECK(hexToBytes(text_hex, &text));
      ++stepNo;
      if (what == "op") {
        Op o = {OpCode(code), uint8_t(ch), uint16_t(index), uint32_t(a), uint32_t(b), uint32_t(c),
                text.empty() ? nullptr : reinterpret_cast<const char*>(text.data()), uint16_t(text.size())};
        const Status s = sessionDo(&g_s, o);
        if (int(s) != status) printf("session %s step %d: %s want %lld\n", name.c_str(), stepNo, statusName(s), status);
        CHECK_EQ(int(s), status);
        CHECK_EQ(s == Status::Ok ? 1 : 0, ok);
      } else if (what == "undo") {
        CHECK_EQ(sessionUndo(&g_s) ? 1 : 0, ok);
      } else if (what == "redo") {
        CHECK_EQ(sessionRedo(&g_s) ? 1 : 0, ok);
      } else CHECK(!"step kind");
      const std::string got = hexOfProfile(g_s.work);
      if (got != rec) printf("session %s step %d: record differs\n", name.c_str(), stepNo);
      CHECK(got == rec);
      CHECK_EQ(sessionCanUndo(g_s) ? 1 : 0, cu);
      CHECK_EQ(sessionCanRedo(g_s) ? 1 : 0, cr);
      CHECK_EQ(g_s.revision, rev);
    }
    CHECK(stepNo >= 1);
  }
}

// The history against a model: a vector of snapshots with the same rules, written plainly.
static void testRandomSteps() {
  Xorshift32 r(0x5E55u);
  for (int run = 0; run < 40; ++run) {
    const uint16_t cap = uint16_t(r.range(2, 33));
    CHECK(sessionInit(&g_s, g_hist, cap) == Status::Ok);
    Profile start;
    randomStart(r, &start);
    CHECK(sessionLoad(&g_s, start) == Status::Ok);
    std::vector<Profile> model(1, start);
    size_t pos = 0;
    uint32_t rev = g_s.revision;
    static Profile cand, scratch;
    for (int i = 0; i < 250; ++i) {
      ++g_random;
      const uint32_t k = r.below(10);
      if (k == 0 || k == 1) {                                   // undo / redo
        const bool undo = k == 0;
        const bool can = undo ? pos > 0 : pos + 1 < model.size();
        CHECK_EQ(undo ? sessionUndo(&g_s) : sessionRedo(&g_s), can);
        if (can) { pos += undo ? -1 : 1; ++rev; }
      } else if (k == 2) {                                       // a drag: modelled through its op
        const uint8_t ch = uint8_t(r.below(3));
        const uint32_t x = r.below(65537), y = r.below(65537);
        const bool paint = r.below(2) == 0;
        const Status st = sessionDrag(&g_s, paint ? ToolId::PaintHigh : ToolId::MoveEdge, Snap::Deg1, ch, x, y, 600);
        Profile before = model[pos];
        if (st == Status::Ok && !profilesEqual(g_s.work, before)) {   // drag changed it: follow
          if (pos + 1 < model.size()) model.resize(pos + 1);
          if (model.size() == cap) model.erase(model.begin());
          model.push_back(g_s.work);
          pos = model.size() - 1;
          ++rev;
        }
      } else {
        OpText txt;
        const Op o = randomOp(r, g_s.work, &txt);
        cand = model[pos];
        const Status want = apply(cand, o, scratch);
        const Status got = sessionDo(&g_s, o);
        CHECK(got == want);
        if (want == Status::Ok && !profilesEqual(cand, model[pos])) {
          if (pos + 1 < model.size()) model.resize(pos + 1);
          if (model.size() == cap) model.erase(model.begin());
          model.push_back(cand);
          pos = model.size() - 1;
          ++rev;
        }
      }
      CHECK(profilesEqual(g_s.work, model[pos]));
      CHECK(validateProfile(g_s.work) == Status::Ok);
      CHECK_EQ(g_s.revision, rev);
      CHECK_EQ(g_s.count, model.size());
      CHECK_EQ(g_s.pos, pos);
      CHECK_EQ(sessionCanUndo(g_s) ? 1 : 0, pos > 0 ? 1 : 0);
      CHECK_EQ(sessionCanRedo(g_s) ? 1 : 0, pos + 1 < model.size() ? 1 : 0);
    }
  }
}

int main() {
  std::vector<std::string> lines;
  if (!readLines(kEditFixture, &lines)) { printf("missing %s\n", kEditFixture); return 2; }
  testInit();
  testDragArgs();
  testDragRows(lines);
  testSessionRows(lines);
  testRandomSteps();
  printf("test_sig_edit_session: %d checks, %d failure(s)\n", sigtest::checks(), sigtest::failures());
  printf("edit_session: drags=%d sessions=%d random_steps=%d failures=%d\n", g_drags, g_sessions, g_random,
         sigtest::failures());
  return sigtest::failures() == 0 ? 0 : 1;
}
