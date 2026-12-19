// lib/link_fw/pack_file_lfs.h - ports::IPackFile on the LittleFS partition (cycle 20, plan 20 §20.3.5, gate FW1).
//
// File 0 is the pack (/lib/profiles.pack), file 1 the compaction temporary (/lib/profiles.tmp), both
// under the VFS mount point of LittleFS. The calls are the POSIX ones of the ESP-IDF VFS, which the
// bundled esp_littlefs 1.23.1 registers (vfs_littlefs_pread, _fsync, _ftruncate, _rename = lfs_rename):
// unlike fs::File they report a failed fsync, and they can truncate. No stdio buffer is used.
//
// The pack stays open between calls (plan 21.5 D-L25 (b): a stored read is one pread). It is closed
// only around the rename of commitTemp. Task context only; one task at a time (the manager task, and
// setup() before it starts). Never from an ISR.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "IPackFile.h"
#include "rec_store/PackStore.h"

namespace link_fw {

class PackFileLfs final : public ports::IPackFile {
 public:
  // `dir` is an absolute VFS path (mount point + "/lib"); it is created if missing. False: the
  // directory cannot be made or the paths do not fit.
  bool begin(const char* dir);
  void end();   // closes both files
  bool size(int file, uint32_t* out) override;
  bool readAt(int file, uint32_t off, uint8_t* dst, uint32_t n) override;
  bool append(int file, const uint8_t* src, uint32_t n) override;
  bool sync(int file) override;
  bool truncate(int file, uint32_t size) override;
  bool commitTemp() override;
  bool removeTemp() override;

 private:
  bool ensureOpen(int file);
  void closeFile(int file);
  char path_[2][72];
  int fd_[2] = {-1, -1};
};

// The core struct over the port (plan 20 §6.4: a composition root binds IPackFile to rec::FileOps).
rec::FileOps fileOpsOf(ports::IPackFile* f);

// The boot probe (plan 20 §20.3.5, assumption A-FW1): the four operations the store needs, each shown
// on scratch files in `dir` (removed afterwards). Every field is 1 only when the operation did what it
// must, checked by reading the data back.
struct Probe { uint8_t append, sync, truncate, rename; };
Probe probe(const char* dir);

}  // namespace link_fw
