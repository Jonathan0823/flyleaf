#include "HabitLinker.h"

#include <Logging.h>
#include <esp_random.h>

#include "HabitTicker.h"
#include "day/DayClock.h"
#include "focus/FocusLog.h"
#include "reading/ClockHint.h"
#include "reading/ReadingLog.h"
#include "records/Record.h"
#include "records/SdRecordIo.h"

namespace habitlinker {

namespace {

void run(const habits::Link kind, const int64_t sessionStart) {
  if (habits::HabitList::knownNoLinked()) return;  // nothing to tick: no SD read at all
  const tasks::DayContext ctx = localday::current();
  if (!ctx.valid || !records::clockIsSane(sessionStart)) {
    reading::clockHint().noteSessionSkipped();  // a Tick that could not be made: Home asks for the clock
    return;
  }

  records::RecordIo& io = records::SdRecordIo::instance();
  habits::HabitList list(io);
  if (!list.load() || list.habits().empty()) return;

  // The Day's bounds: the session belongs to the Day it started in.
  const localday::DayBounds bounds = localday::boundsAt(sessionStart);
  const int64_t from = bounds.from;
  const int64_t to = bounds.to;
  habits::DayTotals totals;
  totals.readMinutes = [&](int64_t, uint32_t& minutes) {
    reading::ReadingLog log(io);
    return log.minutesRead(from, to, minutes);
  };
  totals.focusCompleted = [&](int64_t, uint32_t& sessions) {
    focuslog::FocusLog log(io);
    return log.completedBetween(from, to, sessions);
  };

  habits::TickLog ticks(io);
  habits::TickBook book(ticks);
  const size_t made =
      habits::applyLinkedHabits(list, book, kind, sessionStart, ctx, totals, esp_random() & 0x3FFFFFFFu);
  if (made > 0) LOG_INF("HABIT", "%u Linked Habit(s) ticked", static_cast<unsigned>(made));
}

}  // namespace

void onExpenseSaved(const int64_t day) {
  if (habits::HabitList::knownNoLinked()) return;  // nothing to tick: no SD read at all
  const tasks::DayContext ctx = localday::current();
  if (!ctx.valid) return;  // an Expense can't be saved without a clock, so this is a race at most

  records::RecordIo& io = records::SdRecordIo::instance();
  habits::HabitList list(io);
  if (!list.load() || list.habits().empty()) return;
  habits::TickLog ticks(io);
  habits::TickBook book(ticks);
  const size_t made = habits::applyExpenseLinkedHabits(list, book, day, ctx, esp_random() & 0x3FFFFFFFu);
  if (made > 0) LOG_INF("HABIT", "%u Linked Habit(s) ticked by an Expense", static_cast<unsigned>(made));
}

void onReadingSaved(const int64_t sessionStart) { run(habits::Link::Reading, sessionStart); }

void onFocusCompleted(const int64_t sessionStart) { run(habits::Link::Focus, sessionStart); }

}  // namespace habitlinker
