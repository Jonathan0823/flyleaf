#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "HabitRules.h"
#include "records/MonthlyLog.h"
#include "records/PsramAllocator.h"

// Ticks (GLOSSARY.md): the Record that a Habit was done on a Day. One file per calendar month of the Tick's
// DAY (local), /.flyleaf/ticks/YYYY-MM.jsonl, appended like every Record of what happened (docs/adr/0001).
// The calendar therefore reads only the shown month's file. Pure: file access goes through a RecordIo.
//
//   {"id","t":"tick","v":1,"c","u"[,"del"],"habit":"<Habit id>","day":"YYYY-MM-DD","auto":true|false}
//
// Each change appends a new line with the same id (the newest wins): taking a Tick back marks it deleted
// ("del"), ticking the Day again appends the same id without "del". So a Day never has two Ticks for one
// Habit, before or after a restart. "auto" says who made the latest change to the Tick; a deleted line with
// "auto":true is an undone automatic Tick (it holds for that Day, see habits::TickState).
namespace habits {

constexpr char kTickType[] = "tick";
constexpr uint32_t kTickSchemaVersion = 1;
constexpr char kTicksDir[] = "/.flyleaf/ticks";

struct Tick {
  char id[17] = {};     // 16 characters + NUL
  char habit[17] = {};  // the Habit's id
  int64_t day = 0;
  int64_t created = 0;
  bool automatic = false;
  bool deleted = false;
  uint32_t version = 1;  // the Record's schema version; a newer one is never rewritten (see TickLog::set)
};

// Every Tick of one month's file (latest line per id, deleted ones included), held in PSRAM.
class MonthTicks {
 public:
  int year = 0;
  int month = 0;
  using List = std::vector<Tick, records::PsramAllocator<Tick>>;
  const List& items() const { return list; }

  // The live Tick, else the newest other one, for a Habit on a Day. Null when there is none.
  const Tick* find(std::string_view habit, int64_t day) const;
  bool ticked(std::string_view habit, int64_t day) const;
  TickState state(std::string_view habit, int64_t day) const;
  // The newest Day of any Tick on file (deleted ones too), kNoDay when empty.
  int64_t newestDay() const;

 private:
  friend class TickLog;
  List list;
};

class TickLog {
 public:
  enum class Result { Ok, NoClock, BadDay, NewerSchema, TooLarge, IoError, OutOfMemory };

  explicit TickLog(records::RecordIo& io, const char* dir = kTicksDir);

  // Reads one month's file once. False on a read error or when PSRAM ran out (out is empty then).
  bool load(int year, int month, MonthTicks& out) const;

  // A Tick whose Record has a newer schema version than this firmware knows is left alone: NewerSchema.
  // Ticks (on) or un-ticks (off) a Habit on a Day, in the month view that holds that Day. Needs a sane
  // clock (`now`), else NoClock and nothing is written. Ticking an already ticked Day (or un-ticking an
  // unticked one) is a no-op that returns Ok, so a Tick is never duplicated. `random` is 30 bits from the
  // hardware RNG. The view is updated only when the write succeeded.
  Result set(MonthTicks& view, std::string_view habit, int64_t day, bool on, bool automatic, int64_t now,
             uint32_t random);

 private:
  static Result map(records::MonthlyLog::Result r);
  records::MonthlyLog log;
};

// Two months of Ticks kept in memory (the shown month and its neighbour), loaded on demand, so walking a
// streak back across a month boundary reads each file once. A failed read is remembered in readFailed()
// and reads as "not ticked".
class TickBook {
 public:
  explicit TickBook(TickLog& log) : ticks(log) {}

  bool ticked(std::string_view habit, int64_t day);
  TickState state(std::string_view habit, int64_t day);
  // The newest Tick Day in `today`'s month and the next one (a clock set back shows up there). Returns
  // kNewestUnknown when one of those files could not be read: the check cannot be trusted then, and nothing is
  // remembered, so the next call reads again. The answer is remembered for that `today`, follows swap(), is
  // forgotten by clear() and kept up to date by set(), so ticking never has to ask again. Today's month
  // takes a free slot; any other uncached month is read into a scratch copy, so this never pushes a cached month (the
  // one on screen) out.
  // setTick calls it itself; screens call prepare() before taking the render lock so that no read happens in it.
  int64_t newestDay(int64_t today);
  bool prepare(int64_t today) { return newestDay(today) != kNewestUnknown; }
  // True when newestDay(today) answers from memory, without a read.
  bool prepared(int64_t today) const { return newestKnown && newestToday == today; }
  TickLog::Result set(std::string_view habit, int64_t day, bool on, bool automatic, int64_t now, uint32_t random);
  // Forget everything cached (the files may have changed: Transfer, a new Day).
  void clear();
  // Exchanges everything cached with `other`: load into a spare book off the render lock, then swap it in.
  void swap(TickBook& other);
  bool readFailed() const { return failed; }
  void resetFailure() { failed = false; }

 private:
  MonthTicks* view(int year, int month);
  // The cached month, else `scratch` loaded from the card (no slot is evicted). Null when it could not be read.
  const MonthTicks* peek(int year, int month, MonthTicks& scratch);
  bool inNewestWindow(int64_t day) const;

  TickLog& ticks;
  MonthTicks slots[2];
  bool filled[2] = {false, false};
  unsigned stamp[2] = {0, 0};
  unsigned clock = 0;
  bool failed = false;
  bool newestKnown = false;
  int64_t newestToday = 0;  // the Day newest was worked out for
  int64_t newest = kNoDay;  // the newest Tick Day of newestToday's month and the next
};

}  // namespace habits
