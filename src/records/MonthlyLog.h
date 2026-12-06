#pragma once

#include <string>
#include <vector>

#include "Record.h"
#include "RecordIo.h"

namespace records {

// Records of what happened (sessions, Ticks): added to the end of one file per
// month, "<dir>/YYYY-MM.jsonl" (UTC month, see utcYearMonth). Lines are never
// edited: a change is a new line with the same id, and the newest line wins
// (see latestPerId). A cut-off last line is ignored when reading and trimmed
// before the next append.
class MonthlyLog {
 public:
  enum class Result { Ok, BadRecord, NewerSchema, TooLarge, IoError };

  static constexpr size_t kMaxFileBytes = 512 * 1024;

  MonthlyLog(RecordIo& io, std::string dir, uint32_t maxVersion);

  std::string pathFor(int year, int month) const;

  // `line` is a full Record line without newline. A failed write is rolled back
  // (the file is cut to its old size). Does not check the clock: callers check
  // clockIsSane() before building the record.
  Result append(int year, int month, const std::string& line);

  // Complete, valid Record lines of the month, oldest first. A missing month is
  // empty. False on a read error or a file over the cap.
  bool readMonth(int year, int month, std::vector<std::string>& lines) const;

  // Keeps the newest line of each id (ordered by each id's first appearance).
  // Deleted Records are dropped unless `includeDeleted`.
  static std::vector<std::string> latestPerId(const std::vector<std::string>& lines, bool includeDeleted = false);

 private:
  RecordIo& io;
  std::string dir;
  uint32_t maxVersion;
};

}  // namespace records
