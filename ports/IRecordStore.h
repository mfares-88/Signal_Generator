// ports/IRecordStore.h - the record-level store port: what a composition root hands to the profile
// executor (cycle 20, plan 20 §6.4). A platform or the simulator binds it to a rec::PackStore.
//
// The value types (rec::Err, rec::Row, rec::Stats) are defined by core/rec_store/PackStore.h, which
// lands in gate L2. This header only declares them, so that it compiles on its own at G1; a user
// of the port includes PackStore.h for the definitions. The underlying type of Err is fixed here
// and in PackStore.h alike.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace rec {
enum class Err : uint8_t;
struct Row;
struct Stats;
}  // namespace rec

namespace ports {
struct IRecordStore {
  virtual rec::Err put(const uint8_t* rec, uint16_t len, char out_key[64], uint32_t* out_crc) = 0;
  virtual rec::Err get(const char* key, uint8_t* dst, uint16_t cap, uint16_t* out_len) = 0;
  virtual rec::Err del(const char* key) = 0;
  virtual uint32_t list(uint32_t from, rec::Row* rows, uint32_t max) = 0;
  virtual rec::Err compact() = 0;
  virtual rec::Stats stats() = 0;
 protected:
  ~IRecordStore() = default;
};
}  // namespace ports
