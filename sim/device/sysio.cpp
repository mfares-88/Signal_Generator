// sim/device/sysio.cpp - see sysio.h.
#include "sysio.h"

#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <vector>

namespace simdev {
namespace sys {

int pid() { return int(getpid()); }

namespace {
volatile sig_atomic_t g_stop = 0;
void onSignal(int) { g_stop = 1; }
}  // namespace
void installSignals() {
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = onSignal;
  sigaction(SIGTERM, &sa, nullptr);
  sigaction(SIGINT, &sa, nullptr);
  signal(SIGPIPE, SIG_IGN);
}
bool stopRequested() { return g_stop != 0; }
void closeFd(int fd) { close(fd); }
long readFd(int fd, void* dst, size_t n) { return long(read(fd, dst, n)); }

namespace {
bool writeAll(int fd, const uint8_t* src, uint32_t n) {
  while (n > 0) {
    const ssize_t r = write(fd, src, n);
    if (r <= 0) return false;
    src += r;
    n -= uint32_t(r);
  }
  return true;
}
}  // namespace

bool fileSize(const char* path, uint32_t* out, bool* missing) {
  struct stat st;
  *missing = false;
  if (stat(path, &st) != 0) { *out = 0; *missing = errno == ENOENT; return *missing; }
  *out = uint32_t(st.st_size);
  return true;
}

bool readAt(const char* path, uint32_t off, uint8_t* dst, uint32_t n) {
  const int fd = open(path, O_RDONLY);
  if (fd < 0) return false;
  bool ok = true;
  while (n > 0) {
    const ssize_t r = pread(fd, dst, n, off_t(off));
    if (r <= 0) { ok = false; break; }
    dst += r;
    off += uint32_t(r);
    n -= uint32_t(r);
  }
  close(fd);
  return ok;
}

bool appendTo(const char* path, const uint8_t* src, uint32_t n) {
  const int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0600);
  if (fd < 0) return false;
  const bool ok = writeAll(fd, src, n);
  close(fd);
  return ok;
}

bool syncFile(const char* path) {
  const int fd = open(path, O_RDONLY);
  if (fd < 0) return false;
  const bool ok = fsync(fd) == 0;
  close(fd);
  return ok;
}

bool truncateFile(const char* path, uint32_t size) {
  const int fd = open(path, O_WRONLY | O_CREAT, 0600);
  if (fd < 0) return false;
  const bool ok = ftruncate(fd, off_t(size)) == 0;
  close(fd);
  return ok;
}

bool renameFile(const char* from, const char* to) { return rename(from, to) == 0; }
void removeFile(const char* path) { unlink(path); }

bool copyFile(const char* from, const char* to) {
  const int in = open(from, O_RDONLY);
  if (in < 0) return false;
  const int out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (out < 0) { close(in); return false; }
  uint8_t buf[4096];
  bool ok = true;
  for (;;) {
    const ssize_t r = read(in, buf, sizeof buf);
    if (r < 0) { ok = false; break; }
    if (r == 0) break;
    if (!writeAll(out, buf, uint32_t(r))) { ok = false; break; }
  }
  close(in);
  if (fsync(out) != 0) ok = false;
  close(out);
  return ok;
}

bool emptyFile(const char* path) {
  const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return false;
  close(fd);
  return true;
}

bool flipMiddleByte(const char* path, std::string* err) {
  struct stat st;
  if (stat(path, &st) != 0 || st.st_size < 2) { *err = "nothing to damage"; return false; }
  const int fd = open(path, O_RDWR);
  if (fd < 0) { *err = "cannot open the store"; return false; }
  const off_t mid = st.st_size / 2;
  uint8_t b = 0;
  bool ok = pread(fd, &b, 1, mid) == 1;
  b ^= 0x55;
  ok = ok && pwrite(fd, &b, 1, mid) == 1 && fsync(fd) == 0;
  close(fd);
  if (!ok) *err = "cannot flip a byte";
  return ok;
}

std::string makeTemp(const char* dir) {
  std::string t = std::string(dir && *dir ? dir : "/tmp") + "/simdev.XXXXXX";
  std::vector<char> b(t.begin(), t.end());
  b.push_back(0);
  const int fd = mkstemp(b.data());
  if (fd >= 0) close(fd);
  return b.data();
}

}  // namespace sys
}  // namespace simdev
