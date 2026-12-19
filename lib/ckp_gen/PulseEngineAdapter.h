// lib/ckp_gen/PulseEngineAdapter.h - ports::IPulseEngine over TableCkpGenerator (cycle 16, plan 16
// §6.10, G8).
//
// Each function is one call of the generator with the same arguments, converted between the
// generator's types (GenError, GenHealth, PatternRef) and the executor's (app::EngErr, app::Health,
// app::EngineTable). The static_asserts pin every enumerator of the two enum pairs, so a reorder on
// either side fails the build. Task context only: nothing here runs in or is called from onAlarm.
#pragma once
#include <stdint.h>

#include "IPulseEngine.h"
#include "TableCkpGenerator.h"

static_assert((uint8_t)app::EngErr::Ok == (uint8_t)GenError::OK, "EngErr::Ok");
static_assert((uint8_t)app::EngErr::NotInitialized == (uint8_t)GenError::NOT_INITIALIZED, "EngErr::NotInitialized");
static_assert((uint8_t)app::EngErr::NoTable == (uint8_t)GenError::NO_TABLE, "EngErr::NoTable");
static_assert((uint8_t)app::EngErr::BadSlotCount == (uint8_t)GenError::BAD_SLOT_COUNT, "EngErr::BadSlotCount");
static_assert((uint8_t)app::EngErr::BadRpm == (uint8_t)GenError::BAD_RPM, "EngErr::BadRpm");
static_assert((uint8_t)app::EngErr::TimerFail == (uint8_t)GenError::TIMER_FAIL, "EngErr::TimerFail");
static_assert((uint8_t)app::EngErr::GpioFail == (uint8_t)GenError::GPIO_FAIL, "EngErr::GpioFail");
static_assert((uint8_t)app::EngErr::BufferOverflow == (uint8_t)GenError::BUFFER_OVERFLOW, "EngErr::BufferOverflow");
static_assert((uint8_t)app::EngErr::PeriodTooShort == (uint8_t)GenError::PERIOD_TOO_SHORT, "EngErr::PeriodTooShort");
static_assert((uint8_t)app::EngErr::WrongCore == (uint8_t)GenError::WRONG_CORE, "EngErr::WrongCore");

static_assert((uint8_t)app::HealthEvent::None == (uint8_t)stall_detect::Event::None, "HealthEvent::None");
static_assert((uint8_t)app::HealthEvent::Stalled == (uint8_t)stall_detect::Event::Stalled, "HealthEvent::Stalled");
static_assert((uint8_t)app::HealthEvent::Persisting == (uint8_t)stall_detect::Event::Persisting, "HealthEvent::Persisting");
static_assert((uint8_t)app::HealthEvent::Resumed == (uint8_t)stall_detect::Event::Resumed, "HealthEvent::Resumed");
static_assert((uint8_t)app::HealthEvent::Cleared == (uint8_t)stall_detect::Event::Cleared, "HealthEvent::Cleared");

class PulseEngineAdapter final : public ports::IPulseEngine {
 public:
  explicit PulseEngineAdapter(TableCkpGenerator& gen) : gen_(gen) {}

  // Same numbers (the static_asserts above), so the conversion is a cast.
  static app::EngErr toEng(GenError e) { return static_cast<app::EngErr>(static_cast<uint8_t>(e)); }

  // The generator reads only table, slot_count and degrees of the reference (apply()).
  app::EngErr apply(const app::EngineTable& t, uint32_t rpm) override {
    return toEng(gen_.applyR(PatternRef{t.slots, t.slot_count, t.degrees, 0.0f, 0, nullptr}, rpm));
  }
  app::EngErr setRpm(uint32_t rpm) override { return toEng(gen_.setRpmR(rpm)); }
  app::EngErr start() override { return toEng(gen_.startR()); }
  app::EngErr stop() override { return toEng(gen_.stopR()); }
  void setInvert(uint8_t channel_mask) override { gen_.setInverted(channel_mask); }
  uint8_t invert() override { return gen_.getInverted(); }
  bool running() override { return gen_.isRunning(); }
  // False: *out untouched (the generator's healthPoll left its own record unread).
  bool healthPoll(uint32_t now_us, app::Health* out) override {
    GenHealth h{};
    if (!gen_.healthPoll(now_us, &h)) return false;
    out->event         = static_cast<app::HealthEvent>(static_cast<uint8_t>(h.event));
    out->running       = h.running;
    out->stalled       = h.stalled;
    out->recover_tried = h.recover_tried;
    out->recover_ok    = h.recover_ok;
    out->stall_count   = h.stall_count;
    out->rpm_rejects   = h.rpm_rejects;
    out->rpm           = h.rpm;
    out->age_ms        = h.age_ms;
    out->limit_ms      = h.limit_ms;
    out->period_ticks  = h.period_ticks;
    out->bound_ticks   = h.bound_ticks;
    out->count0        = h.count0;
    out->count1        = h.count1;
    out->edge          = h.edge;
    return true;
  }
  uint16_t edgeCounter() override { return gen_.getEdgeCounter(); }
  uint32_t cycleStartUs() override { return gen_.getCycleStartUs(); }
  uint32_t cycleDurationUs() override { return gen_.getCycleDurationUs(); }
  bool debugFreeze() override { return gen_.debugFreezeTimer(); }

 private:
  TableCkpGenerator& gen_;
};
