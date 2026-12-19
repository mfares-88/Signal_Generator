// lib/ui_lvgl/serial_cli.cpp - see serial_cli.h. The parser lives in core/app_core/Dispatch.cpp.
#include "serial_cli.h"

#include <Arduino.h>

#include "AppHost.h"
#include "app_core/Dispatch.h"

namespace {

app::SerialSession s_session;

bool     ioReady(void*)             { return static_cast<bool>(Serial); }
int      ioAvailable(void*)         { return Serial.available(); }
int      ioPeek(void*)              { return Serial.peek(); }
int      ioRead(void*)              { return Serial.read(); }
uint32_t ioNowMs(void*)             { return millis(); }
void     ioSleepMs(void*, uint32_t ms) { delay(ms); }

const app::SerialIo kIo = {nullptr, &ioReady, &ioAvailable, &ioPeek, &ioRead, &ioNowMs, &ioSleepMs};

}  // namespace

void serialCliBegin() { app::serialBegin(&s_session); }

int serialCliPoll() { return app::serialPoll(&s_session, kIo, appHostSerial()); }
