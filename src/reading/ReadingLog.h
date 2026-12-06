#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "records/MonthlyLog.h"
#include "records/RecordIo.h"

// Reading Session Records (issue #59): one saved line per finished reading session, in one file per UTC month,
// "/.flyleaf/reading/YYYY-MM.jsonl" (docs/adr/0001, records::MonthlyLog). Pure: no firmware headers.
//
//   {"id":"...","t":"reading","v":1,"c":..,"u":..,"book":"/path.epub","title":"...",
//    "s":<start epoch>,"e":<end epoch>,"d":<active seconds>,"pg":<pages turned>,
//    "sp":<start progress, basis points>,"ep":<end progress>,"fin":true}      ("fin" only when the book was finished)
//
// A session belongs to the Day (local midnight to midnight) it started in; the file is chosen by the UTC month of
// its start. Every query takes the Day's [from, to) bounds as UTC epochs: the caller owns the time zone.
namespace reading {

constexpr const char* kDir = "/.flyleaf/reading";
constexpr const char* kType = "reading";
constexpr uint32_t kSchemaVersion = 1;
constexpr size_t kMaxBookBytes = 240;
constexpr size_t kMaxTitleBytes = 120;

struct SessionRecord {
  std::string id;
  std::string book;   // path of the book on the SD card
  std::string title;  // may be empty
  int64_t start = 0;  // UTC epoch seconds
  int64_t end = 0;
  uint32_t seconds = 0;  // active reading time (idle tail cut off)
  uint32_t pages = 0;    // page turns
  uint16_t startBp = 0;  // progress in basis points (0..10000)
  uint16_t endBp = 0;
  bool finished = false;
};

// Full Record line for `s` (created and updated = now). Book and title are cut to their byte limits.
std::string buildLine(const SessionRecord& s, int64_t now);
// False for a line that is not a reading Record or lacks a field.
bool parseLine(std::string_view line, SessionRecord& out);

struct Totals {
  uint32_t seconds = 0;
  uint32_t pages = 0;
  uint32_t sessions = 0;
  uint32_t booksFinished = 0;  // distinct books with a finishing session
  uint32_t minutes() const { return seconds / 60; }
};

// Sums the sessions that started in [from, to). Newest line per id wins, deleted ones are ignored.
Totals totalsBetween(const std::vector<std::string>& lines, int64_t from, int64_t to);

class ReadingLog {
 public:
  using Result = records::MonthlyLog::Result;

  explicit ReadingLog(records::RecordIo& io, const char* dir = kDir);

  // The caller checks records::clockIsSane(s.start) first. The id is made by the caller (records::makeId).
  Result append(const SessionRecord& s, int64_t now);

  // Reads only the monthly files that [from, to) touches (at most three). False on a read error.
  bool totalsBetween(int64_t from, int64_t to, Totals& out) const;

  // The query #61 (Linked Habits) uses: whole minutes read in [dayStart, dayEnd), i.e. on one Day.
  // Returns false (and 0) on a read error.
  bool minutesRead(int64_t dayStart, int64_t dayEnd, uint32_t& minutes) const;

 private:
  records::MonthlyLog log;
};

}  // namespace reading
