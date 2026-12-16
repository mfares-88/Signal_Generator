// lib/storage/LittleFSInit.cpp
//
// LittleFS bring-up (M0.3). WROOM env compiles this to no-op stubs.
//
// Partition-label note (Finding 9, Option A): partition is named `spiffs`
// in partitions_signalgen.csv (subtype `spiffs`) — this is the arduino-esp32
// LittleFS convention. Matching name and subtype suppresses the
// gen_esp32part.py warning. We still pass the explicit label "spiffs" to
// LittleFS.begin() for clarity.

#include "LittleFSInit.h"

#include <stddef.h>
#include <string.h>

#include "ILog.h"

namespace {
    // Set once by littleFsSetLog() before initLittleFS(); nullptr drops the text.
    ports::ILog* s_log = nullptr;
}

void littleFsSetLog(ports::ILog* log) { s_log = log; }

#if defined(SIGGEN_USE_LITTLEFS)

#include <Arduino.h>
#include <LittleFS.h>
#include <stdarg.h>
#include <stdio.h>

namespace {
    bool s_mounted = false;

    // One formatted write of the bytes the serial printf of cycle 15 wrote (one write per
    // line). Both formatted lines of this file are far below the buffer size.
    void logf(const char* fmt, ...) {
        if (s_log == nullptr) return;
        char buf[128];
        va_list ap;
        va_start(ap, fmt);
        const int n = vsnprintf(buf, sizeof buf, fmt, ap);
        va_end(ap);
        if (n <= 0) return;
        s_log->write(buf, ((size_t)n < sizeof buf) ? (size_t)n : sizeof buf - 1);
    }

    // A fixed text, written as given (a former println text carries its CR LF).
    void logText(const char* text) {
        if (s_log != nullptr) s_log->write(text, strlen(text));
    }
}

bool initLittleFS() {
    if (s_mounted) return true;

    // begin(formatOnFail=true, basePath, maxOpenFiles, partitionLabel="spiffs")
    // First boot after the M0.3 partition swap will hit the format-on-fail
    // path and lay down a fresh filesystem.
    if (!LittleFS.begin(true, "/littlefs", 10, "spiffs")) {
        logText("[LittleFS] mount failed even with format-on-fail\r\n");
        return false;
    }

    s_mounted = true;
    logf("[LittleFS] mounted: total=%u used=%u\n",
                  (unsigned)LittleFS.totalBytes(),
                  (unsigned)LittleFS.usedBytes());
    return true;
}

bool littleFsSmokeTest() {
    if (!s_mounted && !initLittleFS()) return false;

    static const char* kPath    = "/test.txt";
    static const char* kPayload = "siggen-m0.3";

    // Write
    {
        File f = LittleFS.open(kPath, "w");
        if (!f) {
            logText("[LittleFS] smoke: open-for-write failed\r\n");
            return false;
        }
        const size_t n = f.write(reinterpret_cast<const uint8_t*>(kPayload),
                                 strlen(kPayload));
        f.close();
        if (n != strlen(kPayload)) {
            logText("[LittleFS] smoke: short write\r\n");
            return false;
        }
    }

    // Read back
    {
        File f = LittleFS.open(kPath, "r");
        if (!f) {
            logText("[LittleFS] smoke: open-for-read failed\r\n");
            return false;
        }
        char buf[32] = {0};
        const size_t n = f.readBytes(buf, sizeof(buf) - 1);
        f.close();
        if (n != strlen(kPayload) || strcmp(buf, kPayload) != 0) {
            logf("[LittleFS] smoke: mismatch n=%u buf='%s'\n",
                          (unsigned)n, buf);
            return false;
        }
    }

    logText("[LittleFS] smoke test passed\r\n");
    return true;
}

#else // !SIGGEN_USE_LITTLEFS  --  WROOM / any env without a LittleFS partition

bool initLittleFS()      { return true; }
bool littleFsSmokeTest() { return true; }

#endif // SIGGEN_USE_LITTLEFS
