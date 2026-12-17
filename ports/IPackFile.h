// ports/IPackFile.h - the file-level store port: the seven operations of rec::FileOps as a virtual
// struct, for a platform file backend (LittleFS later). A composition root binds it to the core
// struct (cycle 20, plan 20 §6.4). File 0 is the pack, file 1 the compaction temporary.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ports {
struct IPackFile {
  virtual bool size(int file, uint32_t* out) = 0;                        // a missing file has size 0
  virtual bool readAt(int file, uint32_t off, uint8_t* dst, uint32_t n) = 0;
  virtual bool append(int file, const uint8_t* src, uint32_t n) = 0;     // false: no space or I/O error
  virtual bool sync(int file) = 0;                                       // false: the data may not be durable
  virtual bool truncate(int file, uint32_t size) = 0;
  virtual bool commitTemp() = 0;                                         // file 1 replaces file 0, atomically
  virtual bool removeTemp() = 0;
 protected:
  ~IPackFile() = default;
};
}  // namespace ports
