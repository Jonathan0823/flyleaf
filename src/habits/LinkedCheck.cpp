#include "LinkedCheck.h"

#include "focus/FocusLog.h"
#include "reading/ReadingLog.h"
#include "records/Record.h"

namespace habitlinker {

namespace {
enum class Shortcut : uint8_t { Unknown, None, Some };
Shortcut shortcut = Shortcut::Unknown;
}  // namespace

bool knownNoLinked() { return shortcut == Shortcut::None; }

void forgetShortcut() { shortcut = Shortcut::Unknown; }

void noteHabitFile(const bool readOk, const bool anyLinked) {
  shortcut = !readOk ? Shortcut::Unknown : anyLinked ? Shortcut::Some : Shortcut::None;
}

habits::DayTotals totalsFor(records::RecordIo& io, const localday::DayBounds& bounds) {
  habits::DayTotals totals;
  totals.readMinutes = [&io, bounds](int64_t, uint32_t& minutes) {
    const reading::ReadingLog log(io);
    return log.minutesRead(bounds.from, bounds.to, minutes);
  };
  totals.focusCompleted = [&io, bounds](int64_t, uint32_t& sessions) {
    const focuslog::FocusLog log(io);
    return log.completedBetween(bounds.from, bounds.to, sessions);
  };
  return totals;
}

Outcome check(records::RecordIo& io, const tasks::DayContext& ctx, const Saved& saved, const uint32_t random) {
  Outcome outcome;
  const bool isExpense = saved.kind == Saved::Kind::Expense;
  // Choosing the Day an Expense already has is no news.
  if (isExpense && saved.previousDay && *saved.previousDay == saved.day) return outcome;
  if (knownNoLinked()) return outcome;  // nothing to tick: no SD read at all
  if (!ctx.valid || (!isExpense && !records::clockIsSane(saved.sessionStart))) {
    outcome.clockMissing = !isExpense;  // an Expense can't be saved without a clock, so that is a race at most
    return outcome;
  }

  habits::HabitList list(io);
  if (!list.load() || list.habits().empty()) return outcome;

  const int64_t day = isExpense ? saved.day : habits::sessionDay(saved.sessionStart);
  habits::DayTotals totals;  // filled only for a session: an Expense needs no totals, and filling them allocates
  habits::Link kind = habits::Link::Expense;
  habits::AmountFn amount = [](uint32_t& count) {
    count = habits::kExpenseLinkAmount;  // the Expense that was just saved is the one the Day needs
    return true;
  };
  if (saved.kind == Saved::Kind::ReadingSession) {
    totals = totalsFor(io, localday::boundsOfDay(day));
    kind = habits::Link::Reading;
    amount = [&totals, day](uint32_t& minutes) { return totals.readMinutes && totals.readMinutes(day, minutes); };
  } else if (saved.kind == Saved::Kind::FocusSession) {
    totals = totalsFor(io, localday::boundsOfDay(day));
    kind = habits::Link::Focus;
    amount = [&totals, day](uint32_t& sessions) {
      return totals.focusCompleted && totals.focusCompleted(day, sessions);
    };
  }

  habits::TickLog ticks(io);
  habits::TickBook book(ticks);
  outcome.ticked = habits::tickLinkedHabits(list, book, kind, day, amount, ctx, random);
  return outcome;
}

}  // namespace habitlinker
