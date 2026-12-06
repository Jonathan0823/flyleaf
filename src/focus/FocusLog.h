#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "records/MonthlyLog.h"

// Focus Sessions (GLOSSARY.md): each Pomodoro work phase is one Record of type "focus" in a monthly
// log (/.flyleaf/focus/YYYY-MM.jsonl, UTC month of the start). Breaks are not recorded. Pure: file
// access goes through a RecordIo, so it is host-tested in test/focus_log.
//
//   {"id","t":"focus","v":1,"c","u","s":<start>,"w":<planned seconds>
//    [,"intent":"...","task":"<Task id>"][,"e":<end>,"ok":true][,"o":"done|part|not|none"]}
//
// Life of one line (each change appends a new line with the same id, the newest wins):
//   start     s, w, intent, task                   running
//   phase end e, ok (true: the timer ran out)      waiting for the Outcome
//   answer    o = done | part | not                closed
//   stop / next phase without an answer: o = none  closed
// A Focus Session without "o" is open. A Session belongs to the Day it started in.
namespace focuslog {

constexpr char kType[] = "focus";
constexpr uint32_t kSchemaVersion = 1;
constexpr char kDir[] = "/.flyleaf/focus";
constexpr size_t kMaxIntentBytes = 200;

enum class Outcome : uint8_t {
  Pending,     // no answer yet (no "o")
  Done,        // "done"
  Partly,      // "part"
  NotDone,     // "not"
  Unanswered,  // "none": closed without an answer (stopped, or the next phase began)
};

const char* outcomeName(Outcome outcome);

struct Entry {
  std::string id;
  int64_t start = 0;
  int64_t end = 0;  // 0 while the work phase is running
  uint32_t plannedSeconds = 0;
  bool completed = false;  // the timer ran out (not skipped or stopped)
  Outcome outcome = Outcome::Pending;
  std::string intent;  // empty = started without one
  std::string taskId;  // empty = the Intent is free text, or none
  bool isOpen() const { return outcome == Outcome::Pending; }
  bool isRunning() const { return isOpen() && end == 0; }
};

// Line building and reading (no I/O).
std::string newSessionLine(std::string_view id, int64_t start, uint32_t plannedSeconds, std::string_view intent,
                           std::string_view taskId);
bool parseEntry(std::string_view line, Entry& out);  // false for deleted or foreign Records
// Copy of the line with the new state; other members are kept byte for byte.
std::string withEnd(std::string_view line, int64_t end, bool completed, int64_t now);
std::string withOutcome(std::string_view line, Outcome outcome, int64_t now);

struct Totals {
  uint32_t started = 0;    // Focus Sessions started in the range
  uint32_t completed = 0;  // of those, the timer ran out
  uint32_t done = 0;       // of those, the Outcome was "done"
  uint32_t partly = 0;
  uint32_t notDone = 0;
};

class FocusLog {
 public:
  enum class Result { Ok, NoClock, NothingOpen, NewerSchema, TooLarge, IoError, OutOfMemory };

  explicit FocusLog(records::RecordIo& io, const char* dir = kDir);

  // Starts a Focus Session at `now` (UTC epoch seconds; needs records::clockIsSane, else NoClock and
  // nothing is written). An older open Session is closed first as Unanswered. `random` is 30 bits from
  // the hardware RNG. The new id goes to `newId`.
  Result begin(int64_t now, uint32_t random, uint32_t plannedSeconds, std::string_view intent, std::string_view taskId,
               std::string* newId = nullptr);

  // The newest open Session of this or the previous month. False when there is none or on a read error.
  bool findOpen(int64_t now, Entry& out) const;

  // The work phase ended (completed = the timer ran out) at `endedAt`: waits for the Outcome.
  Result end(int64_t now, int64_t endedAt, bool completed);
  // The user's answer; closes the open Session.
  Result answer(int64_t now, Outcome outcome);
  // Closes the open Session without an answer (stop, or a new phase started). Ends it at `now` when it was running.
  Result closeUnanswered(int64_t now);

  // Query API for Linked Habits (#61): Sessions that STARTED in [from, to) (UTC epoch seconds; use local
  // midnights for a Day). False on a read error.
  bool totalsBetween(int64_t from, int64_t to, Totals& out) const;
  // "Focus Sessions completed on Day X": the timer ran out. Counts Sessions that STARTED in the range, by
  // start Day (not by the Day they ended). Pass the Day's local midnight and the next one.
  bool completedBetween(int64_t from, int64_t to, uint32_t& count) const;

 private:
  Result appendLine(int64_t start, const std::string& line);
  static Result mapAppend(records::MonthlyLog::Result r);
  bool latestEntries(int year, int month, records::LineList& lines) const;
  // As findOpen; readFailed is set when a month could not be read (a missing month counts as empty).
  bool findOpen(int64_t now, Entry& out, bool& readFailed) const;
  Result closeOpen(int64_t now, int64_t endedAt, bool setEnd, bool completed, Outcome outcome);

  records::MonthlyLog log;
  // What this instance last wrote: the open Session line is kept in RAM, so ending and answering it reads no
  // file. Unknown (after a restart, or a failed write) falls back to reading the month files once.
  enum class OpenState : uint8_t { Unknown, None, Open };
  OpenState openState = OpenState::Unknown;
  Entry openEntry;
  std::string openLine;
};

}  // namespace focuslog
