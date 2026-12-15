// test_dsl_profile_parity.cpp - the DSL compiler (lib/dsl) and the signal core
// (core/sig_compile) must describe the same waveform (plan 13, section 6.12, G6).
//
// For each source: dslCompile() output equals the canonical rotation (first rising
// edge of the lowest used bit to slot 0 - the rule of canonicalizeBuffer) of
// eventsToTable(compileProfile(profile), slot_count), and degrees == cycle_deg.
// The DSL-to-Profile conversion below is test-local: pin 1 -> CKP, pin 2 -> CMP1,
// pin 3 -> CMP2; S -> symmetric; M -> missing; A -> windows.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "sig_test_util.h"
#include "../lib/dsl/Parser.h"
#include "../lib/dsl/Compiler.h"
#include "sig_compile/Compile.h"
#include "sig_compile/Events.h"
#include "sig_model/Angle.h"
#include "sig_model/Profile.h"

namespace {

// Convert a parsed AST into a Profile. Returns false if the source is outside the
// shape this test understands (pin not 1..3).
bool toProfile(const ProgramAst& ast, sig::Profile* p) {
  memset(p, 0, sizeof *p);
  strcpy(p->key, "parity");
  uint16_t used = 0;
  for (const WheelDef& w : ast.wheels) {
    if (w.pin < 1 || w.pin > 3) return false;
    sig::Channel& c = p->ch[w.pin - 1];
    c.enabled = true;
    if (w.kind == WheelKind::Symmetric) {
      c.mode = sig::Mode::Symmetric;
      c.teeth = w.total_teeth;
      c.duty_num = uint8_t(w.duty_num);
      c.duty_den = uint8_t(w.duty_den);
    } else if (w.kind == WheelKind::Missing) {
      c.mode = sig::Mode::Missing;
      c.teeth = w.total_teeth;
      c.duty_num = uint8_t(w.duty_num);
      c.duty_den = uint8_t(w.duty_den);
    } else {
      c.mode = sig::Mode::Windows;
    }
    used = uint16_t(used | (1u << (w.pin - 1)));
  }
  // Pool words in channel order (0, 1, 2).
  uint16_t at = 0;
  for (int ch = 0; ch < sig::kChannels; ++ch) {
    for (const WheelDef& w : ast.wheels) {
      if (w.pin - 1 != ch) continue;
      sig::Channel& c = p->ch[ch];
      if (w.kind == WheelKind::Missing) {
        uint16_t k = 0;
        for (const DslRunEntry& r : w.runs) {
          p->pool[at + k++] = sig::makeRun(r.suffix == 't' ? sig::RunType::Teeth : sig::RunType::Missing, r.value);
        }
        c.word_count = uint16_t(w.runs.size());
      } else if (w.kind == WheelKind::Angular) {
        const uint32_t span = (w.rotation == Rotation::CCW) ? 720u : 360u;
        const size_t n = w.angular.size();
        const bool even = (n % 2) == 0;
        uint16_t words = 0;
        if (even) p->pool[at + words++] = 0;
        uint32_t cum = 0;
        for (size_t i = 0; i + 1 < n; ++i) {   // every boundary except the last
          cum += w.angular[i].degrees;
          p->pool[at + words++] = sig::bamOfFraction(cum, span);
        }
        c.initial_high = !even;
        c.word_count = words;
        at = uint16_t(at + words);
        continue;
      }
      at = uint16_t(at + c.word_count);
    }
  }
  return true;
}

void checkSource(const char* src) {
  printf("-- %s\n", src);
  char err[96] = {0};
  uint16_t off = 0;
  ProgramAst* ast = parse(src, err, sizeof err, &off);
  CHECK(ast != nullptr);
  if (!ast) return;
  static sig::Profile prof;
  const bool conv = toProfile(*ast, &prof);
  CHECK(conv);
  uint8_t lowest = 0;
  for (const WheelDef& w : ast->wheels) {
    const uint8_t bit = uint8_t(1u << (w.pin - 1));
    if (lowest == 0 || bit < lowest) lowest = bit;
  }
  freeProgramAst(ast);
  if (!conv) return;

  DslResult r = dslCompile(src);
  CHECK(r.ok);
  if (!r.ok) { dslFree(r.pattern); return; }

  static sig::EdgeEvent ev[4096];
  sig::CompileInfo info{0, 0};
  const sig::Status st = sig::compileProfile(prof, sig::CompileOptions{}, ev, 4096, &info);
  CHECK_EQ(int(st), int(sig::Status::Ok));
  if (st == sig::Status::Ok) {
    CHECK_EQ(r.pattern.degrees, info.cycle_deg);
    const uint32_t n = r.pattern.slot_count;
    static uint8_t raster[4096], rotated[4096];
    CHECK_EQ(int(sig::eventsToTable(ev, info.count, n, raster)), int(sig::Status::Ok));
    uint32_t rot = 0;
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t prev = (i + n - 1) % n;
      if ((raster[i] & lowest) && !(raster[prev] & lowest)) { rot = i; break; }
    }
    for (uint32_t i = 0; i < n; ++i) rotated[i] = raster[(i + rot) % n];
    uint32_t bad = 0;
    for (uint32_t i = 0; i < n; ++i) if (rotated[i] != r.pattern.table[i]) ++bad;
    CHECK_EQ(bad, 0);
  }
  dslFree(r.pattern);
}

}  // namespace

int main() {
  static const char* const kSources[] = {
      "1,C,M,1/2,36,35t,1m : 2,c,A,10,710",
      "1,C,M,1/2,36,35t,1m : 2,c,A,30,90,60,540",
      "1,C,M,1/2,60,58t,2m : 2,c,S,1/4,4",
      "1,C,M,1/2,36,35t,1m : 2,c,M,1/2,4,1t,1m,2t",
      "1,C,S,1/2,4 : 2,c,A,90,630 : 3,c,A,180,180,90,270",
      "1,C,M,1/2,60,58t,2m : 2,c,S,1/2,1",
      "1,C,M,1/2,60,58t,2m : 2,c,S,1/2,2",
      "1,C,S,1/2,2",
      "1,C,M,1/2,60,58t,2m",
      "1,C,S,1/3,7",
      "1,C,A,40,20,40,20,40,20,40,20,40,20,40,20",
      "1,C,A,100,20,240 : 2,c,S,2/5,3",
      "1,C,S,1/2,360 : 2,c,A,1,719",
      "1,C,M,1/2,36,16t,2m,16t,2m : 2,c,S,1/3,5 : 3,c,A,7,713",
  };
  for (const char* s : kSources) checkSource(s);
  CHECK_EQ(sizeof kSources / sizeof kSources[0], 14);
  return sigtest::finish("test_dsl_profile_parity");
}
