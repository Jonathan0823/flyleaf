#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "JsonLine.h"

// The envelope every Record shares (docs/adr/0001): a stable ID, its type, the
// schema version, created and updated times and a deleted mark. A Record is one
// JSON object on one line: the envelope members first, then the type's own.
//   {"id":"01KB2M9Q3X7A4F2H","t":"task","v":1,"c":1790000000,"u":1790000000,"title":"..."}
// Times are UTC epoch seconds. "del" (epoch seconds) is present only when deleted.
namespace records {

constexpr size_t kMaxLineBytes = 1024;  // one Record line, without the newline

struct Header {
  std::string id;
  std::string type;
  uint32_t version = 1;
  int64_t created = 0;
  int64_t updated = 0;
  int64_t deleted = 0;  // 0 = not deleted
  bool isDeleted() const { return deleted != 0; }
};

// Starts a Record line: writes the envelope. Add type fields, then finish().
LineWriter newRecordWriter(const Header& h);

// Reads the envelope. False when a member is missing, wrong or the id is invalid.
bool parseHeader(std::string_view line, Header& out);

// Returns `line` marked deleted at `now` (sets "del" and "u"); other members
// are kept byte for byte. Empty string on a bad line.
std::string withDeleted(std::string_view line, int64_t now);

// Clock check: a time before 2026-01-01 UTC means the clock was never set.
constexpr int64_t kMinSaneEpoch = 1767225600;
constexpr bool clockIsSane(int64_t utcEpoch) { return utcEpoch >= kMinSaneEpoch; }

// Calendar month (UTC) of an epoch, for choosing a monthly log file.
void utcYearMonth(int64_t utcEpoch, int& year, int& month);

}  // namespace records
