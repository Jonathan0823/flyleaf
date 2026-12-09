#pragma once

#include <string>
#include <vector>

#include "PsramAllocator.h"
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
  enum class Result { Ok, BadRecord, NewerSchema, TooLarge, IoError, OutOfMemory };

  static constexpr size_t kMaxFileBytes = 512 * 1024;

  MonthlyLog(RecordIo& io, std::string dir, uint32_t maxVersion);

  std::string pathFor(int year, int month) const;

  // `line` is a full Record line without newline. A failed write is rolled back
  // (the file is cut to its old size). Does not check the clock: callers check
  // clockIsSane() before building the record.
  Result append(int year, int month, const std::string& line);

  // Complete, valid Record lines of the month, oldest first. A missing month is
  // empty. False on a read error, a file over the cap or out of PSRAM (see
  // lastReadRanOutOfMemory()). The lines are held in PSRAM.
  bool readMonth(int year, int month, LineList& lines) const;
  bool lastReadRanOutOfMemory() const { return readOom; }

  // Keeps the newest line of each id (ordered by each id's first appearance).
  // Deleted Records are dropped unless `includeDeleted`.
  // When given, `outOfMemory` is set if the result was cut short by a failed allocation.
  static LineList latestPerId(const LineList& lines, bool includeDeleted = false, bool* outOfMemory = nullptr);

  // Whether a line of `lineBytes` would still fit in the month's file (Ok), or TooLarge / IoError. Writes nothing.
  Result hasRoomFor(int year, int month, size_t lineBytes) const;

 private:
  RecordIo& io;
  std::string dir;
  uint32_t maxVersion;
  mutable bool readOom = false;
  // The file last appended to successfully this boot: it ends on a line break and has this size, so the next
  // append skips the directory, size and tail checks. Any failure forgets it.
  std::string checkedPath;
  size_t checkedSize = 0;
  // The file's size up to the end of its last complete line (a torn last line left out), read from its tail.
  Result completeSize(const std::string& path, size_t size, size_t& complete) const;
};

}  // namespace records
