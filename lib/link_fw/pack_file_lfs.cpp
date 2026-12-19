// lib/link_fw/pack_file_lfs.cpp - see pack_file_lfs.h.
//
// Verified against the vendored framework (arduino-esp32 3.3.13, ESP-IDF 5.5.6 prebuilt libraries):
// libvfs.a defines open, pread, write, lseek, fsync, ftruncate, rename, unlink, stat, mkdir as the VFS
// entry points; libjoltwallet__littlefs.a (esp_littlefs 1.23.1, littlefs 2.11) registers the LittleFS
// side of each (vfs_littlefs_pread, _fsync, _ftruncate, _rename, ...). Prototypes: newlib sys/unistd.h.
#include "pack_file_lfs.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace link_fw {
namespace {

const char* const kFileName[2] = {"/profiles.pack", "/profiles.tmp"};

bool makeDir(const char* dir) {
  struct stat st;
  if (::stat(dir, &st) == 0) return S_ISDIR(st.st_mode);
  return ::mkdir(dir, 0775) == 0;
}

bool writeAll(int fd, const uint8_t* src, uint32_t n) {
  while (n > 0) {
    const ssize_t r = ::write(fd, src, n);
    if (r <= 0) return false;
    src += r;
    n -= uint32_t(r);
  }
  return true;
}

bool readAll(int fd, uint32_t off, uint8_t* dst, uint32_t n) {
  while (n > 0) {
    const ssize_t r = ::pread(fd, dst, n, off_t(off));
    if (r <= 0) return false;
    dst += r;
    off += uint32_t(r);
    n -= uint32_t(r);
  }
  return true;
}

// The size of an open file: its end, unflushed writes included.
bool endOf(int fd, uint32_t* out) {
  const off_t e = ::lseek(fd, 0, SEEK_END);
  if (e < 0) return false;
  *out = uint32_t(e);
  return true;
}

bool appendAt(int fd, const uint8_t* src, uint32_t n) {
  return ::lseek(fd, 0, SEEK_END) >= 0 && writeAll(fd, src, n);
}

bool validFile(int file) { return file == 0 || file == 1; }

}  // namespace

bool PackFileLfs::begin(const char* dir) {
  end();
  for (int i = 0; i < 2; ++i) {
    const int n = snprintf(path_[i], sizeof path_[i], "%s%s", dir, kFileName[i]);
    if (n <= 0 || size_t(n) >= sizeof path_[i]) return false;
  }
  return makeDir(dir);
}

void PackFileLfs::end() {
  closeFile(0);
  closeFile(1);
}

bool PackFileLfs::ensureOpen(int file) {
  if (fd_[file] >= 0) return true;
  fd_[file] = ::open(path_[file], O_RDWR | O_CREAT, 0664);
  return fd_[file] >= 0;
}

void PackFileLfs::closeFile(int file) {
  if (fd_[file] >= 0) (void)::close(fd_[file]);
  fd_[file] = -1;
}

bool PackFileLfs::size(int file, uint32_t* out) {
  if (!validFile(file) || out == nullptr) return false;
  if (fd_[file] >= 0) return endOf(fd_[file], out);
  struct stat st;   // not open: a missing file has size 0 and is not created here
  if (::stat(path_[file], &st) != 0) {
    *out = 0;
    return errno == ENOENT;
  }
  *out = uint32_t(st.st_size);
  return true;
}

bool PackFileLfs::readAt(int file, uint32_t off, uint8_t* dst, uint32_t n) {
  if (!validFile(file) || (dst == nullptr && n > 0)) return false;
  return ensureOpen(file) && readAll(fd_[file], off, dst, n);
}

bool PackFileLfs::append(int file, const uint8_t* src, uint32_t n) {
  if (!validFile(file) || (src == nullptr && n > 0)) return false;
  return ensureOpen(file) && appendAt(fd_[file], src, n);
}

bool PackFileLfs::sync(int file) {
  if (!validFile(file)) return false;
  return ensureOpen(file) && ::fsync(fd_[file]) == 0;
}

bool PackFileLfs::truncate(int file, uint32_t size) {
  if (!validFile(file)) return false;
  return ensureOpen(file) && ::ftruncate(fd_[file], off_t(size)) == 0;
}

bool PackFileLfs::commitTemp() {
  // The store synced file 1 before this call. Neither file is open across the rename.
  bool ok = fd_[1] >= 0 && ::close(fd_[1]) == 0;
  fd_[1] = -1;
  closeFile(0);
  ok = ok && ::rename(path_[1], path_[0]) == 0;
  const bool reopened = ensureOpen(0);   // the pack is open again whatever happened
  return ok && reopened;
}

bool PackFileLfs::removeTemp() {
  closeFile(1);
  return ::unlink(path_[1]) == 0 || errno == ENOENT;
}

rec::FileOps fileOpsOf(ports::IPackFile* f) {
  rec::FileOps o;
  o.ctx = f;
  o.size = [](void* c, int file, uint32_t* out) { return static_cast<ports::IPackFile*>(c)->size(file, out); };
  o.readAt = [](void* c, int file, uint32_t off, uint8_t* dst, uint32_t n) {
    return static_cast<ports::IPackFile*>(c)->readAt(file, off, dst, n);
  };
  o.append = [](void* c, int file, const uint8_t* src, uint32_t n) {
    return static_cast<ports::IPackFile*>(c)->append(file, src, n);
  };
  o.sync = [](void* c, int file) { return static_cast<ports::IPackFile*>(c)->sync(file); };
  o.truncate = [](void* c, int file, uint32_t size) { return static_cast<ports::IPackFile*>(c)->truncate(file, size); };
  o.commitTemp = [](void* c) { return static_cast<ports::IPackFile*>(c)->commitTemp(); };
  o.removeTemp = [](void* c) { return static_cast<ports::IPackFile*>(c)->removeTemp(); };
  return o;
}

Probe probe(const char* dir) {
  Probe r = {0, 0, 0, 0};
  char a[80];
  char b[80];
  const int na = snprintf(a, sizeof a, "%s/probe.a", dir);
  const int nb = snprintf(b, sizeof b, "%s/probe.b", dir);
  if (na <= 0 || size_t(na) >= sizeof a || nb <= 0 || size_t(nb) >= sizeof b || !makeDir(dir)) return r;

  uint8_t pat[64];
  uint8_t got[64];
  for (uint32_t i = 0; i < sizeof pat; ++i) pat[i] = uint8_t(i * 7u + 3u);
  uint32_t e = 0;

  // append: two writes at the end; the size and the bytes read back
  int fd = ::open(a, O_RDWR | O_CREAT | O_TRUNC, 0664);
  if (fd >= 0) {
    const bool ok = appendAt(fd, pat, 32) && appendAt(fd, pat + 32, 32) && endOf(fd, &e) && e == 64 &&
                    readAll(fd, 0, got, 64) && memcmp(got, pat, 64) == 0;
    r.append = ok ? 1 : 0;
    // sync: fsync, close, open again: the 64 bytes are there
    bool s = ::fsync(fd) == 0;
    s = (::close(fd) == 0) && s;
    fd = ::open(a, O_RDWR);
    s = s && fd >= 0 && endOf(fd, &e) && e == 64 && readAll(fd, 0, got, 64) && memcmp(got, pat, 64) == 0;
    r.sync = (s && ok) ? 1 : 0;
    // truncate: the open file is cut; an append continues at the new end; the cut part is gone
    if (fd >= 0) {
      const bool t = ::ftruncate(fd, 40) == 0 && endOf(fd, &e) && e == 40 && appendAt(fd, pat, 8) &&
                     ::fsync(fd) == 0 && endOf(fd, &e) && e == 48 && readAll(fd, 0, got, 48) &&
                     memcmp(got, pat, 40) == 0 && memcmp(got + 40, pat, 8) == 0;
      r.truncate = t ? 1 : 0;
      (void)::close(fd);
    }
  }

  // rename over an existing file: the target then holds the source's bytes; the source is gone
  uint8_t inv[16];
  for (uint32_t i = 0; i < sizeof inv; ++i) inv[i] = uint8_t(~pat[i]);
  fd = ::open(b, O_RDWR | O_CREAT | O_TRUNC, 0664);
  if (fd >= 0) {
    bool w = appendAt(fd, inv, sizeof inv) && ::fsync(fd) == 0;
    w = (::close(fd) == 0) && w;
    struct stat st;
    if (w && ::stat(a, &st) == 0 && ::rename(b, a) == 0) {
      fd = ::open(a, O_RDONLY);
      const bool same = fd >= 0 && endOf(fd, &e) && e == sizeof inv && readAll(fd, 0, got, sizeof inv) &&
                        memcmp(got, inv, sizeof inv) == 0;
      if (fd >= 0) (void)::close(fd);
      const bool gone = ::stat(b, &st) != 0 && errno == ENOENT;
      r.rename = (same && gone) ? 1 : 0;
    }
  }
  (void)::unlink(a);
  (void)::unlink(b);
  return r;
}

}  // namespace link_fw
