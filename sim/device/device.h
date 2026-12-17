// sim/device/device.h - the simulated device (cycle 20 gate L4, plan 20 section 6.7).
// The core as a PC program: the record store on a stdio file, the profile library, the command
// executor with a simulated engine, and the protocol-1 control verbs. Transport independent:
// main.cpp owns the sockets and gives every client a linkp::Session over this device.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "app_core/AppState.h"
#include "app_core/Dispatch.h"
#include "app_core/Executor.h"
#include "app_core/UiPolicy.h"
#include "app_profile/AppProfile.h"
#include "link_proto/Session.h"
#include "rec_store/PackStore.h"

namespace simdev {

struct Opts {
  uint32_t records = 1000;
  uint32_t max_bytes = 262144;
  uint32_t events_max = 163840;
  app::UiClass ui = app::UiClass::Headless;
  bool proto1 = false;
  std::string store;            // pack file; empty: a private temporary file, removed at exit
};

// One complete frame, "\n" included (the convention of linkp::Host::emit).
typedef std::function<void(const char*, size_t)> Emit;

class Device;
// The ctx of a linkp::Host: the device and where this call's frames go.
struct Conn {
  Device* dev;
  Emit emit;
};

class Device {
 public:
  explicit Device(const Opts& o);
  ~Device();
  Device(const Device&) = delete;
  Device& operator=(const Device&) = delete;

  const linkp::Caps& caps() const { return caps_; }
  const Opts& opts() const { return o_; }
  sig::EdgeEvent* events() { return ev_.data(); }
  size_t eventCap() const { return ev_.size(); }

  // The host side of a linkp::Session. `emit` receives the frames of the call in progress.
  linkp::Host host(Conn* c);
  // Executes a protocol-1 frame (hello, list, the control verbs); frames go to `emit`.
  void legacy(const char* line, const Emit& emit);

  std::string linkFrame() const;
  std::string telFrame() const;
  void catalog(const Emit& emit) const;

  // ---- control channel (stdin of the program, never on the wire) ----
  bool load(const std::string& packFile, std::string* err);   // replace the store by a copy, reopen
  bool reset(std::string* err);                               // empty store, nothing applied
  bool damage(std::string* err);                              // flip one byte in the middle of the pack, reopen
  void failSync(uint32_t n) { fail_sync_ = n; }               // the n-th sync from now fails (0: none)

  // ---- tests of the device itself ----
  const rec::Stats stats() const { return rec::stats(&ps_); }
  bool running() const { return state_.running != 0; }

  // Used by the static adapters in device.cpp.
  struct Impl;

 private:
  friend struct Impl;
  void openStore();
  void resetExec();

  Opts o_;
  std::string path_, tmp_;
  bool own_file_ = false;
  uint32_t fail_sync_ = 0;
  bool eng_run_ = false;
  uint8_t eng_inv_ = 0;
  uint32_t eng_rpm_ = 0;
  std::vector<rec::IndexEntry> idx_;
  std::vector<rec::RowCache> cache_;
  std::vector<uint8_t> entry_buf_, rec_scratch_;
  std::vector<sig::EdgeEvent> ev_;
  rec::PackStore ps_;
  rec::Err open_err_ = rec::Err::Ok;
  app_profile::State prof_;
  app::Exec exec_;
  app::ExecPorts ports_;
  app::Host dhost_;
  app::AppState state_;
  const Emit* cur_ = nullptr;
  linkp::Caps caps_;
  std::string verbs_;
};

}  // namespace simdev
