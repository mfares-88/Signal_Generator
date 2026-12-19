// test/reference/frozen16/shim/TableCkpGenerator.h - scripted engine for the frozen manager text.
// Every call goes to the fake engine of world16.cpp, which records it and applies the scripted
// faults. Codes 0..9 of the world equal the ten GenError values.
#pragma once
#include "CkpGenerator.h"

class TableCkpGenerator : public IGenerator {
 public:
  bool begin(int, int, int) override { return true; }
  bool apply(const PatternRef& ref, uint32_t rpm) override { return applyR(ref, rpm) == GenError::OK; }
  bool setRpm(uint32_t rpm) override { return setRpmR(rpm) == GenError::OK; }
  void setInverted(uint8_t mask) override;
  uint8_t getInverted() const override;
  bool start() override { return startR() == GenError::OK; }
  bool stop() override { return stopR() == GenError::OK; }
  uint16_t getEdgeCounter() const override;
  bool isRunning() const override;
  bool isReady() const override { return true; }
  bool healthPoll(uint32_t now_us, GenHealth* out) override;
  GenError applyR(const PatternRef& ref, uint32_t rpm) override;
  GenError setRpmR(uint32_t rpm) override;
  GenError startR() override;
  GenError stopR() override;
  uint32_t getCycleStartUs() const override;
  uint32_t getCycleDurationUs() const override;
  bool debugFreezeTimer();
};
