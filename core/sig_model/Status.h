#pragma once
#include <stdint.h>
namespace sig {
enum class Status : uint8_t {
  Ok = 0,
  BadArgument = 1,       // null pointer, zero capacity, count or option out of range
  BadTable = 2,          // a table byte has a bit outside 0x07
  TooManyEvents = 3,     // caller's buffer too small (D24)
  BadEvents = 4,         // an event list violates EV1-EV6
  NoChannel = 10, BadKey = 11, BadText = 12, BadMode = 13, BadSensor = 14, BadTeeth = 15,
  BadDuty = 16, TooFine = 17, BadRuns = 18, BadEdges = 19, PoolOverflow = 20, NotCanonical = 21,
  VrToothTooNarrow = 30,
  VrOverlap = 31,        // reserved: v1 never returns it (section 6.7)
  RecTooShort = 40, RecBadMagic = 41, RecBadVersion = 42, RecBadCrc = 43, RecBadLayout = 44,
  RecTooLong = 45,
  JsonSyntax = 50,       // the text is not one well-formed JSON value (6.2, J3)
  JsonShape = 51,        // well-formed, but a member is unknown, missing, repeated, or of the wrong type or range
  JsonVersion = 52,      // "format" is not "siggen.profile" or "version" is not 1
  JsonTooLong = 53,      // input longer than kMaxProfileJsonInput
};
inline const char* statusName(Status s) noexcept {   // the enumerator's name; "Unknown" otherwise
  switch (s) {
    case Status::Ok: return "Ok";
    case Status::BadArgument: return "BadArgument";
    case Status::BadTable: return "BadTable";
    case Status::TooManyEvents: return "TooManyEvents";
    case Status::BadEvents: return "BadEvents";
    case Status::NoChannel: return "NoChannel";
    case Status::BadKey: return "BadKey";
    case Status::BadText: return "BadText";
    case Status::BadMode: return "BadMode";
    case Status::BadSensor: return "BadSensor";
    case Status::BadTeeth: return "BadTeeth";
    case Status::BadDuty: return "BadDuty";
    case Status::TooFine: return "TooFine";
    case Status::BadRuns: return "BadRuns";
    case Status::BadEdges: return "BadEdges";
    case Status::PoolOverflow: return "PoolOverflow";
    case Status::NotCanonical: return "NotCanonical";
    case Status::VrToothTooNarrow: return "VrToothTooNarrow";
    case Status::VrOverlap: return "VrOverlap";
    case Status::RecTooShort: return "RecTooShort";
    case Status::RecBadMagic: return "RecBadMagic";
    case Status::RecBadVersion: return "RecBadVersion";
    case Status::RecBadCrc: return "RecBadCrc";
    case Status::RecBadLayout: return "RecBadLayout";
    case Status::RecTooLong: return "RecTooLong";
    case Status::JsonSyntax: return "JsonSyntax";
    case Status::JsonShape: return "JsonShape";
    case Status::JsonVersion: return "JsonVersion";
    case Status::JsonTooLong: return "JsonTooLong";
  }
  return "Unknown";
}
}  // namespace sig
