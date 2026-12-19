// lib/link_fw/player_table.cpp - see player_table.h.
//
// No framework call: the engine is reached only through app::execPlayTable and the executor's EngineOps
// (lib/app_exec/ExecBind -> PulseEngineAdapter -> TableCkpGenerator::applyR, which stops the timer, copies
// the table into its internal-DRAM playback buffer and restarts; lib/ckp_gen/TableCkpGenerator.cpp:401-475).
// Nothing here runs in an ISR.
#include "player_table.h"

#include <string.h>

namespace link_fw {
namespace {

constexpr size_t kKeyLen = 64;   // sig::Profile::key and app::ProfileStatus::key

// Static RAM of this module. `exec`, `ports` and `bound` are written once by setup() before the manager
// task exists; `key` and `live` by the manager task only; `active` by the manager task (and setup() before
// it starts) with __atomic_store_n, read on any task with __atomic_load_n.
struct Bind {
  app::Exec* exec;
  const app::ExecPorts* ports;
  // The pattern key handed to the executor must stay valid until the next execPlayTable or pattern change
  // (Executor.h:280). app_profile passes its working profile's key, which the next put or a refused apply
  // overwrites while the table still plays; so the key is copied here, into the buffer that is not live,
  // and that buffer becomes live only when the engine took the table (the same rule as the two tables).
  char key[2][kKeyLen];
  uint8_t live;   // index of the key of the PlayTable that plays (or played last)
  bool bound;
  uint8_t active; // published app::execProfileActive (playerTablePublish); fits the struct's padding
};

Bind s_bind = {};

app::ProfErr playTable(void* ctx, const app::PlayTable& t) {
  Bind* const b = static_cast<Bind*>(ctx);
  const uint8_t idle = uint8_t(b->live ^ 1u);
  char* const k = b->key[idle];
  if (t.key != nullptr) {
    strncpy(k, t.key, kKeyLen - 1);
    k[kKeyLen - 1] = '\0';
  } else {
    k[0] = '\0';
  }
  app::PlayTable copy = t;
  copy.key = k;
  const app::EngErr e = app::execPlayTable(b->exec, *b->ports, copy);
  if (e != app::EngErr::Ok) return profErrOfEngine(e);
  b->live = idle;
  return app::ProfErr::None;
}

// Any task (profile.status runs on the link task): the owner's published copy, never the executor's fields.
bool active(void* ctx) { return __atomic_load_n(&static_cast<const Bind*>(ctx)->active, __ATOMIC_ACQUIRE) != 0; }

// D-L22: put, delete and compaction answer Busy while the output runs. The executor's own flag (written by
// the manager task, which is the caller).
bool running(void* ctx) { return static_cast<const Bind*>(ctx)->exec->running; }

}  // namespace

app::ProfErr profErrOfEngine(app::EngErr e) {
  switch (e) {
    case app::EngErr::Ok: return app::ProfErr::None;
    case app::EngErr::PeriodTooShort: return app::ProfErr::PeriodTooShort;
    case app::EngErr::NoTable:
    case app::EngErr::BadSlotCount:
    case app::EngErr::BufferOverflow: return app::ProfErr::PlayerLimit;
    case app::EngErr::BadRpm: return app::ProfErr::BadArgs;
    case app::EngErr::NotInitialized:
    case app::EngErr::TimerFail:
    case app::EngErr::GpioFail:
    case app::EngErr::WrongCore: return app::ProfErr::Unsupported;
  }
  return app::ProfErr::Unsupported;
}

app_profile::Player playerTableBind(app::Exec* exec, const app::ExecPorts* ports, bool engine_ok) {
  if (s_bind.exec == nullptr && exec != nullptr && ports != nullptr) {
    s_bind.exec = exec;
    s_bind.ports = ports;
    s_bind.live = 0;
    s_bind.bound = engine_ok;
  }
  app_profile::Player p;
  memset(&p, 0, sizeof p);
  p.ctx = &s_bind;
  p.play = nullptr;   // the table player only: app_profile rasters, never hands events over
  if (s_bind.exec != nullptr) p.running = running;   // D-L22 holds with or without a player
  if (s_bind.bound) {
    p.slots_per_360 = kPlayerSlots360;
    p.playTable = playTable;
    p.active = active;
  }   // else slots_per_360 = 0 and play = null: every apply and phase.set answers Unsupported
  return p;
}

void playerTablePublish() {
  if (!s_bind.bound) return;
  const uint8_t a = app::execProfileActive(s_bind.exec) ? 1u : 0u;
  if (__atomic_load_n(&s_bind.active, __ATOMIC_RELAXED) != a) __atomic_store_n(&s_bind.active, a, __ATOMIC_RELEASE);
}

bool playerTableBound() { return s_bind.bound; }

}  // namespace link_fw
