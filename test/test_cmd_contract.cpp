// test/test_cmd_contract.cpp - the CmdType numbers and the Command size are a contract (cycle 20,
// plan 20 §6.1 rule 1, invariant I2, row C.1, mutation M13). The 19 old values keep their numbers,
// the 13 new ones follow as 19..31 (NetRetry is value 31, rev 3), sizeof(CmdPayload) stays 12 on the device, and sizeof(Command)
// equals the constant recorded from c20-base. A value inserted before LoadStored moves every later
// number and fails here.
#include <stdint.h>
#include <stdio.h>

#include "app_core/Command.h"

using app::CmdType;

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// Sizes recorded from the tag c20-base: 64-bit host 32 / 24, the S3 (32-bit) 16 / 12.
constexpr size_t kCommandHost = 32, kPayloadHost = 24, kCommandDevice = 16, kPayloadDevice = 12;

int main() {
  // The 19 old values, by number.
  CHECK((int)CmdType::SetRpm == 0);
  CHECK((int)CmdType::Start == 1);
  CHECK((int)CmdType::Stop == 2);
  CHECK((int)CmdType::SetInvert == 3);
  CHECK((int)CmdType::SelectBuiltin == 4);
  CHECK((int)CmdType::SelectNamed == 5);
  CHECK((int)CmdType::LoadDsl == 6);
  CHECK((int)CmdType::SetSweep == 7);
  CHECK((int)CmdType::CaptureStart == 8);
  CHECK((int)CmdType::CaptureStop == 9);
  CHECK((int)CmdType::SaveUser == 10);
  CHECK((int)CmdType::Status == 11);
  CHECK((int)CmdType::DebugStall == 12);
  CHECK((int)CmdType::DebugIsrCost == 13);
  CHECK((int)CmdType::SaveSettings == 14);
  CHECK((int)CmdType::ReadUserDsl == 15);
  CHECK((int)CmdType::DeleteUser == 16);
  CHECK((int)CmdType::SelectSaved == 17);
  CHECK((int)CmdType::LoadStored == 18);
  // The 13 new values, 19..31, in the order of plan 20 §6.1 and §20.2 (G1-Δ1).
  CHECK((int)CmdType::NetJoin == 19);
  CHECK((int)CmdType::NetForget == 20);
  CHECK((int)CmdType::NetApPassNew == 21);
  CHECK((int)CmdType::NetApPassSet == 22);
  CHECK((int)CmdType::NetScan == 23);
  CHECK((int)CmdType::LinkReport == 24);
  CHECK((int)CmdType::NetScanReport == 25);
  CHECK((int)CmdType::ProfilePut == 26);
  CHECK((int)CmdType::ProfileGet == 27);
  CHECK((int)CmdType::ProfileDelete == 28);
  CHECK((int)CmdType::ProfileApply == 29);
  CHECK((int)CmdType::PhaseSet == 30);
  CHECK((int)CmdType::NetRetry == 31);
  CHECK(sizeof(CmdType) == 1);

  // CallStatus gains Unsupported at the end; the old four keep their numbers.
  CHECK((int)app::CallStatus::Ok == 0);
  CHECK((int)app::CallStatus::NotFound == 1);
  CHECK((int)app::CallStatus::NoMemory == 2);
  CHECK((int)app::CallStatus::Undelivered == 3);
  CHECK((int)app::CallStatus::Unsupported == 4);

  if (sizeof(void*) == 8) {
    CHECK(sizeof(app::CmdPayload) == kPayloadHost);
    CHECK(sizeof(app::Command) == kCommandHost);
  } else if (sizeof(void*) == 4) {
    CHECK(sizeof(app::CmdPayload) == kPayloadDevice);
    CHECK(sizeof(app::Command) == kCommandDevice);
  } else {
    CHECK(false);
  }
  // The new payload members fit inside the old union.
  CHECK(sizeof(app::NetArgs) <= sizeof(app::CmdPayload));
  CHECK(sizeof(app::CmdPayload) >= sizeof(app::SweepArgs));

  printf("cmd_contract_checks=%d\n", g_checks);
  printf("%s checks=%d failures=%d\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
