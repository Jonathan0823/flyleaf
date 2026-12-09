#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "PsramAllocator.h"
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
  enum class Result { Ok, NotFound, CapReached, NewerSchema, BadRecord, TooLarge, IoError, OutOfMemory };

  struct Entry {
    Header header;
    PsramString line;
  };

  // Records live in PSRAM (see PsramAllocator.h).
  using EntryList = std::vector<Entry, PsramAllocator<Entry>>;

  static constexpr size_t kMaxFileBytes = 256 * 1024;

  // `maxVersion`: the newest schema version this firmware writes. `maxLive`:
  // cap on non-deleted Records (0 = none).
  EditableStore(RecordIo& io, std::string path, uint32_t maxVersion, size_t maxLive = 0);

  // Reads the file; a missing file is an empty store, unless a complete temp
  // file from an interrupted save is left (then that is loaded). Lines that aren't a
  // valid Record are skipped (see skippedLines()). False on a read error, a file over the cap or
  // out of PSRAM (see outOfMemory()); the store is empty then.
  bool load();

  const EntryList& entries() const { return items; }
  // True when the last load() failed for lack of PSRAM.
  bool outOfMemory() const { return oom; }
  const Entry* find(const std::string& id) const;
  size_t liveCount() const;
  size_t skippedLines() const { return skipped; }

  // Adds the Record or replaces the one with the same id. `line` is a full
  // Record line (see newRecordWriter). Nothing changes in memory unless the
  // result is Ok, and the main file holds the Record only after Ok. One
  // exception on the card: when the old file was removed and two renames and
  // the size check all failed, the refused Record stays in the only complete
  // copy (path + ".tmp") and a later load() brings it back with the rest,
  // rather than dropping every Record. A stored Record with a newer version
  // than maxVersion is never replaced (NewerSchema).
  Result put(const std::string& line);

  // Adds or replaces several Records in one save (one temp file, one rename). All
  // or nothing: on any result but Ok nothing changed in memory, and the card is
  // as put() leaves it on a failed save. The cap on live Records counts the whole
  // batch; a newer-schema Record is never replaced. A later line of the batch
  // with an id seen earlier in it replaces that line. An empty batch is Ok and
  // writes nothing.
  Result putAll(const std::vector<std::string>& lines);

  Result markDeleted(const std::string& id, int64_t now);

 private:
  // How one applied line of a batch is taken back: it replaced items[index] (previous holds the old Record) or
  // was appended.
  struct Undo {
    size_t index = 0;
    bool appended = false;
    Entry previous;
  };
  // Applies one line in memory only (no save). Leaves everything as it was unless Ok.
  Result applyOne(const std::string& line, Undo& undo);
  Result putRange(const std::string* lines, size_t count);
  Result persist();
  RecordIo::ReadResult recoverTemp(PsramString& data);
  bool failOutOfMemory();  // clears the store, flags oom, returns false

  RecordIo& io;
  std::string path;
  uint32_t maxVersion;
  size_t maxLive;
  EntryList items;
  size_t skipped = 0;
  bool oom = false;
  // The only complete copy is path + ".tmp" (a recovery or a save whose rename failed after the old file was
  // removed). The next save must promote it first: writing a new temp file over it could lose it.
  bool tempPending = false;
  // A rename failed and the main file could not be checked: either file may be the saved state. Every save is
  // refused until one can check again (or load() reads the card afresh).
  bool stateUnknown = false;
  // Another store promoted this store's pending temp file: these Records may be out of date. Saves are refused
  // until load().
  bool stale = false;
};

}  // namespace records
