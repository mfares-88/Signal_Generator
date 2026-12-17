// main.cpp - Loop A driver. One forked child per scenario (the UI code keeps its state in
// statics, so a scenario needs a fresh process), then the audit baseline, expected failures and
// coverage are applied and summary.txt is written. Headless and offline.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "harness.h"
#include "scenarios.h"

namespace {
std::vector<std::string> readLines(const std::string& p) {
  std::vector<std::string> v;
  std::ifstream f(p);
  std::string l;
  while (std::getline(f, l)) v.push_back(l);
  return v;
}
std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> fields(const std::string& l, char sep) {
  std::vector<std::string> v; std::stringstream ss(l); std::string x;
  while (std::getline(ss, x, sep)) v.push_back(x);
  return v;
}
}  // namespace

int main(int argc, char** argv) {
  int w = 480, h = 272, diag = 109;
  bool smoke = false;
  std::string out = ".", cfg = ".", only, hold_name;
  for (int i = 1; i < argc; ++i) {
    if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &w, &h);
    else if (!strcmp(argv[i], "--diag") && i + 1 < argc) diag = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--smoke")) smoke = true;
    else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
    else if (!strcmp(argv[i], "--cfg") && i + 1 < argc) cfg = argv[++i];   // dir of the two lists
    else if (!strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
    else if (!strcmp(argv[i], "--list")) { for (const sim::Scenario& s : sim::scenarios()) printf("%s\n", s.name); return 0; }
  }
  char sz[32]; snprintf(sz, sizeof sz, "%dx%d", w, h);
  const std::string base = out + "/" + sz;
  mkdir(out.c_str(), 0755); mkdir(base.c_str(), 0755);
  setvbuf(stdout, nullptr, _IOLBF, 0);

  // Lists
  std::set<std::string> baseline;
  // Per-size baseline when audit_baseline_<W>x<H>.txt exists (plan 21 6.6), else the shared file.
  std::string base_file = cfg + "/audit_baseline_" + sz + ".txt";
  if (!std::ifstream(base_file).good()) base_file = cfg + "/audit_baseline.txt";
  for (const std::string& l : readLines(base_file)) { std::string t = trim(l); if (!t.empty() && t[0] != '#') baseline.insert(t); }
  std::map<std::string, std::string> xfail;   // scenario -> assertion id
  for (const std::string& l : readLines(cfg + "/expected_fail.txt")) {
    std::string t = trim(l); if (t.empty() || t[0] == '#') continue;
    // <scenario> <assertion id> [<size>]: without a size the line holds at every size
    std::stringstream ss(t); std::string a, b, c; ss >> a >> b >> c;
    if (c.empty() || c == sz) xfail[a] = b;
  }

  int failed = 0, xfail_n = 0, pool = 0, scen_n = 0;
  std::set<std::string> findings, screens, seen, pressed, xfail_findings;
  std::vector<std::string> msgs;
  for (const sim::Scenario& s : sim::scenarios()) {
    if (!only.empty() && only != s.name) continue;
    ++scen_n;
    const std::string dir = base + "/" + s.name;
    mkdir(dir.c_str(), 0755);
    unlink((dir + "/result.txt").c_str());
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
      if (!sim::boot(w, h, diag)) _exit(41);
      sim::beginScenario(s.name, dir.c_str());
      s.fn();
      sim::endScenario();
      _exit(0);
    }
    int st = 0; waitpid(pid, &st, 0);
    std::string first_fail;
    bool crashed = !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
    std::vector<std::string> lines = readLines(dir + "/result.txt");
    bool done = !lines.empty() && lines.back() == "DONE";
    if (crashed || !done) {
      first_fail = "crash";
      char b[64]; snprintf(b, sizeof b, "exit=%d signal=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st) ? WTERMSIG(st) : 0);
      msgs.push_back(std::string(s.name) + " crashed (" + b + ")");
    }
    std::string fail_msg;
    for (const std::string& l : lines) {
      std::vector<std::string> f = fields(l, '\t');
      if (f.empty()) continue;
      if (f[0] == "A" && f.size() >= 3 && f[2] == "FAIL" && first_fail.empty()) { first_fail = f[1]; fail_msg = f.size() > 3 ? f[3] : ""; }
      else if (f[0] == "F" && f.size() > 1) { findings.insert(f[1]); if (xfail.count(s.name)) xfail_findings.insert(f[1]); }
      else if (f[0] == "S" && f.size() > 1) screens.insert(f[1]);
      else if (f[0] == "T" && f.size() > 1) seen.insert(f[1]);
      else if (f[0] == "P" && f.size() > 1) pressed.insert(f[1]);
      else if (f[0] == "POOL" && f.size() > 1) pool = std::max(pool, atoi(f[1].c_str()));
    }
    auto it = xfail.find(s.name);
    const bool expect_fail = it != xfail.end();
    // a keypad finding anywhere is a failure of the scenario at both sizes (checked below)
    if (expect_fail) {
      if (first_fail == it->second) { ++xfail_n; printf("XFAIL %s first failing assertion %s (%s)\n", s.name, first_fail.c_str(), fail_msg.c_str()); }
      else {
        ++failed;
        std::string m = first_fail.empty() ? std::string(s.name) + ": expected failure '" + it->second + "' passed"
                                           : std::string(s.name) + ": expected failure '" + it->second + "' but first failure is '" + first_fail + "' " + fail_msg;
        msgs.push_back(m); printf("FAIL %s\n", m.c_str());
      }
    } else if (!first_fail.empty()) {
      ++failed;
      std::string m = std::string(s.name) + ": " + first_fail + " " + fail_msg;
      msgs.push_back(m); printf("FAIL %s\n", m.c_str());
    } else printf("PASS %s\n", s.name);
  }

  // Findings: keypad findings gate at both sizes; the rest gate at 480x272 against the baseline.
  int waived = 0, new_findings = 0, keypad_findings = 0, smoke_findings = 0;
  std::set<std::string> occurred;
  for (const std::string& f : findings) {
    const bool keypad = f.find(" keypad|") != std::string::npos;
    // At the smoke size a keypad finding gates, except one made only by a scenario that is an
    // expected failure (the unmigrated keypad); at 480x272 keypad lines go through the baseline.
    if (smoke && keypad && !xfail_findings.count(f)) { ++keypad_findings; msgs.push_back("finding " + f); printf("FINDING %s\n", f.c_str()); continue; }
    if (smoke) { ++smoke_findings; continue; }
    if (baseline.count(f)) { ++waived; occurred.insert(f); }
    else { ++new_findings; msgs.push_back("finding " + f); printf("FINDING %s\n", f.c_str()); }
  }
  int nonplan = 0;   // baseline lines of a rule the plan does not allow (only target_min, gap)
  for (const std::string& b : baseline) if (b.rfind("target_min ", 0) != 0 && b.rfind("gap ", 0) != 0) { ++nonplan; printf("NONPLAN-WAIVER %s\n", b.c_str()); }
  int stale = 0;
  if (!smoke && only.empty()) for (const std::string& b : baseline) if (!occurred.count(b)) { ++stale; msgs.push_back("stale waiver " + b); printf("STALE %s\n", b.c_str()); }
  int missing = 0;
  if (only.empty()) for (const char* id : {"home", "advanced", "sweep", "wave"}) if (!screens.count(id)) { ++missing; msgs.push_back(std::string("screen never visited: ") + id); printf("MISSING screen %s\n", id); }
  int untouched = 0;
  for (const std::string& k : seen) if (!pressed.count(k)) ++untouched;
  if (!smoke && pool > 75) { ++new_findings; }
  const int total_findings = keypad_findings + new_findings;
  const bool pass = failed == 0 && total_findings == 0 && stale == 0 && missing == 0;

  FILE* f = fopen((base + "/summary.txt").c_str(), "w");
  if (f) {
    fprintf(f, "status=%s\nscenarios=%d\nfailed=%d\nxfail=%d\nfindings=%d\nwaived=%d\nstale_waivers=%d\n"
               "pool_peak_pct=%d\nuntouched=%d\nsmoke_findings=%d\nnonplan_waivers=%d\nmsg=%s\n",
            pass ? "PASS" : "FAIL", scen_n, failed + (total_findings ? 1 : 0) * 0, xfail_n, total_findings, waived, stale,
            pool, untouched, smoke_findings, nonplan, msgs.empty() ? "-" : msgs[0].c_str());
    fclose(f);
  }
  printf("SUMMARY %s status=%s scenarios=%d failed=%d xfail=%d findings=%d waived=%d stale=%d pool=%d untouched=%d smoke_findings=%d\n",
         sz, pass ? "PASS" : "FAIL", scen_n, failed, xfail_n, total_findings, waived, stale, pool, untouched, smoke_findings);
  return pass ? 0 : 1;
}
