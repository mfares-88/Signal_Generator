// platform/esp/sg_platform/fs_littlefs.cpp - LittleFS mount and smoke test for the ESP-IDF image
// (plan 21 §6.4, D4, R5): implements lib/storage/LittleFSInit.h (the IDF twin of
// lib/storage/LittleFSInit.cpp) and fs_info.h (the compatibility getters of LittleFS.h).
//
// The partition is the one labelled "spiffs" (boards/<board>/partitions.csv; the S3's name), the
// mount point "/littlefs" (the S3's). Log texts are those of LittleFSInit.cpp, byte for byte.
//
// APIs checked against joltwallet/littlefs 1.23.4 include/esp_littlefs.h: esp_vfs_littlefs_conf_t
// (:43-81; base_path, partition_label, format_if_mount_failed), esp_vfs_littlefs_register (:91),
// esp_littlefs_info (:247). The smoke test uses the C library through the VFS (fopen/fwrite/fread).
#include "LittleFSInit.h"
#include "fs_info.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "ILog.h"
#include "esp_littlefs.h"

namespace {

constexpr const char* kLabel = "spiffs";
constexpr const char* kMount = "/littlefs";

// Set once by littleFsSetLog() before initLittleFS(); nullptr drops the text.
ports::ILog* s_log = nullptr;
// Written by initLittleFS() (the main task, before the manager task exists); read after.
bool s_mounted = false;

// One formatted write (one write per line), as LittleFSInit.cpp.
void logf(const char* fmt, ...) {
  if (s_log == nullptr) return;
  char buf[128];
  va_list ap;
  va_start(ap, fmt);
  const int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  s_log->write(buf, (static_cast<size_t>(n) < sizeof buf) ? static_cast<size_t>(n) : sizeof buf - 1);
}

void logText(const char* text) {
  if (s_log != nullptr) s_log->write(text, strlen(text));
}

bool info(size_t* total, size_t* used) {
  *total = 0;
  *used = 0;
  if (!s_mounted) return false;
  return esp_littlefs_info(kLabel, total, used) == ESP_OK;
}

}  // namespace

void littleFsSetLog(ports::ILog* log) { s_log = log; }

bool initLittleFS() {
  if (s_mounted) return true;

  esp_vfs_littlefs_conf_t conf = {};
  conf.base_path = kMount;
  conf.partition_label = kLabel;
  conf.format_if_mount_failed = 1;
  if (esp_vfs_littlefs_register(&conf) != ESP_OK) {
    logText("[LittleFS] mount failed even with format-on-fail\r\n");
    return false;
  }

  s_mounted = true;
  size_t total = 0;
  size_t used = 0;
  (void)info(&total, &used);
  logf("[LittleFS] mounted: total=%u used=%u\n", static_cast<unsigned>(total),
       static_cast<unsigned>(used));
  return true;
}

bool littleFsSmokeTest() {
  if (!s_mounted && !initLittleFS()) return false;

  static const char* kPath = "/littlefs/test.txt";
  static const char* kPayload = "siggen-m0.3";

  // Write
  {
    FILE* f = fopen(kPath, "w");
    if (f == nullptr) {
      logText("[LittleFS] smoke: open-for-write failed\r\n");
      return false;
    }
    const size_t n = fwrite(kPayload, 1, strlen(kPayload), f);
    fclose(f);
    if (n != strlen(kPayload)) {
      logText("[LittleFS] smoke: short write\r\n");
      return false;
    }
  }

  // Read back
  {
    FILE* f = fopen(kPath, "r");
    if (f == nullptr) {
      logText("[LittleFS] smoke: open-for-read failed\r\n");
      return false;
    }
    char buf[32] = {0};
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (n != strlen(kPayload) || strcmp(buf, kPayload) != 0) {
      logf("[LittleFS] smoke: mismatch n=%u buf='%s'\n", static_cast<unsigned>(n), buf);
      return false;
    }
  }

  logText("[LittleFS] smoke test passed\r\n");
  return true;
}

const char* fsMountpoint() { return s_mounted ? kMount : nullptr; }

size_t fsTotalBytes() {
  size_t total = 0;
  size_t used = 0;
  (void)info(&total, &used);
  return total;
}

size_t fsUsedBytes() {
  size_t total = 0;
  size_t used = 0;
  (void)info(&total, &used);
  return used;
}
