#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "HabitTicker.h"
#include "day/Day.h"
#include "records/RecordIo.h"

// The Linked Habit check. A caller reports that something was saved; the check decides which Habits to tick. It
// runs only after a successful save (never on a timer), opens its own Habit list and Tick log each time and
// writes only when a Tick is made. Pure: file access is a RecordIo, so it is host-tested in test/habits from
// saved Records to Ticks. The firmware part (clock, random bits, the "set the clock" hint) is habits/HabitLinker.h.
namespace habitlinker {

// What was saved.
struct Saved {
  enum class Kind : uint8_t { ReadingSession, FocusSession, Expense };
  Kind kind = Kind::ReadingSession;
  int64_t sessionStart = 0;            // sessions: UTC epoch seconds when it started
  int64_t day = 0;                     // Expense: the Day it is on now (tasks::dayOf)
  std::optional<int64_t> previousDay;  // Expense that was edited: the Day it was on before

  static Saved readingSession(int64_t start) { return {Kind::ReadingSession, start, 0, std::nullopt}; }
  static Saved focusSession(int64_t start) { return {Kind::FocusSession, start, 0, std::nullopt}; }
  // A new Expense has no previous Day. An edit gives the Day it had: when that is still its Day, nothing is ticked.
  static Saved expense(int64_t day, std::optional<int64_t> previousDay = std::nullopt) {
    return {Kind::Expense, 0, day, previousDay};
  }
};

struct Outcome {
  size_t ticked = 0;          // Habits ticked by this check
  bool clockMissing = false;  // a session could not be dated: the owner should be asked to set the clock
};

// Checks the Habits linked to what was saved and ticks those that reached their amount. A session counts for the
// Day it started in (a session over midnight counts for the Day before); an Expense counts for its Day, and
// only when that Day is new for it. `random` is 30 bits.
Outcome check(records::RecordIo& io, const tasks::DayContext& ctx, const Saved& saved, uint32_t random);

// One Day's Reading minutes and completed Focus Sessions, read from the logs: what the check compares with the
// Habits' amounts, and what the web Habits list shows as progress. `io` must outlive the result.
habits::DayTotals totalsFor(records::RecordIo& io, const localday::DayBounds& bounds);

// The shortcut that lets a save skip the card: true only when the default Habits file was read or written this
// boot and no Habit has a link. HabitList reports every load and change here; a failed load makes it unknown.
bool knownNoLinked();
void noteHabitFile(bool readOk, bool anyLinked);
void forgetShortcut();

}  // namespace habitlinker
