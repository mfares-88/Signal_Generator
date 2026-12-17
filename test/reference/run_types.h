// test/reference/run_types.h - the scenario and result types shared by the frozen reference and
// the new core in the cycle 15 tests (plan 15 D18, §6.10). No dependency on either side.
#pragma once
#include <stdint.h>
#include <map>
#include <string>
#include <vector>

namespace rt {

struct Arrival {
  uint32_t at;   // virtual ms at which the byte becomes readable
  uint8_t  b;
  bool     synth = false;   // U5 oracle: an inserted byte; the new-core fake does not count it as available
};

struct Scenario {
  std::vector<Arrival> sched;            // non-decreasing `at`
  uint32_t stop_ms = 0xFFFFFFFFu;        // the driver stops advancing the clock past this time
  std::vector<uint8_t> submit_fail;      // by enqueue attempt index: 1 = queue full
  std::vector<uint8_t> alloc_fail;       // by allocation attempt index: 1 = out of memory
  std::map<std::string, std::string> store;   // user patterns (name -> DSL text)
  uint32_t rpm = 0;                      // value of the RPM mirror (R opcode)
  // New core only (the reference has no such state):
  bool queue_full  = false;              // queue stays full until a call is delivered
  bool owner_started = true;
  bool call_undelivered = false;
  bool legacy_runs = false;              // cycle 17 (U5): applied after serialBegin; true = cycle-16 runs
};

struct Result {
  std::string              out;          // every emitted byte, in order
  uint32_t                 emits = 0;    // number of emit calls (new core only)
  std::vector<std::string> cmds;         // accepted commands, normalised (see cmdText)
  uint32_t                 drops = 0;    // failed enqueues that were counted
  uint32_t                 allocs = 0;   // successful text allocations
  uint32_t                 frees = 0;    // frees of non-null text
  uint32_t                 saves = 0;    // settings saves
  int                      handled = 0;  // sum of the poll return values
  uint32_t                 time_ms = 0;  // virtual clock at the end
  int                      legacy_idx = 0;
  uint32_t                 word_runs = 0; // new core only: SerialSession.word_runs at the end
  std::string              left;         // input that was never read
  std::map<std::string, std::string> store;   // user patterns at the end
  std::vector<std::string> calls;        // new core only: synchronous calls, normalised
};

// A scenario whose bytes all arrive at t = 0.
inline Scenario bytes(const std::string& s) {
  Scenario sc;
  for (unsigned char ch : s) sc.sched.push_back({0, ch});
  return sc;
}

// One line per command. Both sides produce exactly this text for the same command:
//   rpm <int32>, start, stop, invert <v>, selb <v>, seln <key>, load <text>,
//   sweep <lo> <hi> <mode> <iv>, capstart <v>, capstop, save name=<n> src=<s|null>,
//   status, stall, isrcost
}  // namespace rt
