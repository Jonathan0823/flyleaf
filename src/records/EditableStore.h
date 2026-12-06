#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Record.h"
#include "RecordIo.h"

namespace records {

// One file of Records the owner edits (Tasks, Habits). The whole file is held in
// memory and rewritten on every change through a temp file and a rename, so a
// cut write never loses the previous version. Records are kept as their raw
// lines: fields this firmware doesn't know survive a rewrite byte for byte.
//
// Deleting marks a Record deleted; it stays in the file (tombstone).
class EditableStore {
 public:
  enum class Result { Ok, NotFound, CapReached, NewerSchema, BadRecord, TooLarge, IoError };

  struct Entry {
    Header header;
    std::string line;
  };

  static constexpr size_t kMaxFileBytes = 256 * 1024;

  // `maxVersion`: the newest schema version this firmware writes. `maxLive`:
  // cap on non-deleted Records (0 = none).
  EditableStore(RecordIo& io, std::string path, uint32_t maxVersion, size_t maxLive = 0);

  // Reads the file; a missing file is an empty store. Lines that aren't a
  // valid Record are skipped (see skippedLines()). False on a read error or a file over the cap.
  bool load();

  const std::vector<Entry>& entries() const { return items; }
  const Entry* find(const std::string& id) const;
  size_t liveCount() const;
  size_t skippedLines() const { return skipped; }

  // Adds the Record or replaces the one with the same id. `line` is a full
  // Record line (see newRecordWriter). Nothing changes in memory or on the
  // card unless the result is Ok. A stored Record with a newer version than
  // maxVersion is never replaced (NewerSchema).
  Result put(const std::string& line);

  Result markDeleted(const std::string& id, int64_t now);

 private:
  Result persist();

  RecordIo& io;
  std::string path;
  uint32_t maxVersion;
  size_t maxLive;
  std::vector<Entry> items;
  size_t skipped = 0;
};

}  // namespace records
