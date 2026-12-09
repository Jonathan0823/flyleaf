#include "HabitTicker.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

#include "records/RecordId.h"

namespace habits {

namespace {
TickResult fromEdit(EditCheck c) {
  switch (c) {
    case EditCheck::Ok:
      break;
    case EditCheck::ClockUnset:
      return TickResult::ClockUnset;
    case EditCheck::ClockBehind:
      return TickResult::ClockBehind;
    case EditCheck::Future:
      return TickResult::Future;
    case EditCheck::BeforeStart:
      return TickResult::BeforeStart;
  }
  return TickResult::SaveFailed;
}

// The ids of the Habits of one link kind, copied (ticking may rebuild the list) into fixed storage: at most
// kMaxHabits ids of kIdLength. A Habit whose id has another length is skipped. Too big for the stack (the hardware
// rule keeps locals under 256 bytes): make() puts it on the heap, null when that fails.
struct IdSnapshot {
  char ids[kMaxHabits][records::kIdLength + 1] = {};
  size_t count = 0;

  void collect(const HabitList& list, Link kind) {
    count = 0;
    for (const Habit& h : list.habits()) {
      if (h.link != kind || h.id.size() != records::kIdLength || count >= kMaxHabits) continue;
      std::memcpy(ids[count], h.id.data(), records::kIdLength);
      ids[count][records::kIdLength] = '\0';
      ++count;
    }
  }

  static std::unique_ptr<IdSnapshot> make(const HabitList& list, Link kind) {
    std::unique_ptr<IdSnapshot> snapshot(new (std::nothrow) IdSnapshot());
    if (snapshot) snapshot->collect(list, kind);
    return snapshot;
  }
};
}  // namespace

TickResult setTick(HabitList& list, TickBook& book, const std::string& habitId, int64_t day, bool on, bool automatic,
                   const tasks::DayContext& ctx, int64_t newestTickDay, uint32_t random) {
  const Habit* habit = list.find(habitId);
  if (habit == nullptr) return TickResult::NotFound;
  if (newestTickDay == kNewestUnknown) return TickResult::ReadFailed;  // the clock check cannot be made
  const int64_t start = startDay(*habit, ctx.utcOffset, ctx.today);
  const EditCheck check = canEditDay(ctx, day, start, newestTickDay);
  if (check != EditCheck::Ok) return fromEdit(check);

  const std::string id(habit->id.data(), habit->id.size());  // the list may rebuild below
  const uint32_t storedBest = habit->best;
  book.resetFailure();
  const TickedFn ticked = [&](int64_t d) { return book.ticked(id, d); };
  const bool wasTicked = ticked(day);
  if (book.readFailed()) return TickResult::ReadFailed;
  if (wasTicked == on) return TickResult::Ok;  // nothing to do: never a second Tick

  // Measured before an un-tick: the run being cut decides whether the best streak can drop.
  const uint32_t runBefore = on ? 0 : runThrough(ticked, day, ctx.today);
  if (book.readFailed()) return TickResult::ReadFailed;

  const TickLog::Result r = book.set(id, day, on, automatic, ctx.now, random);
  if (r == TickLog::Result::OutOfMemory) return TickResult::OutOfMemory;
  if (r != TickLog::Result::Ok) return TickResult::SaveFailed;

  const uint32_t best = on ? bestAfterTick(storedBest, ticked, day, ctx.today)
                           : bestAfterRemoval(storedBest, runBefore, ticked,
                                              std::min(start, day - static_cast<int64_t>(runBefore)), ctx.today);
  if (book.readFailed()) return TickResult::Ok;  // the Tick is saved; the best streak stays as it was
  if (best != storedBest) list.setBest(id, best, ctx.now);
  return TickResult::Ok;
}

size_t applyLinkedHabits(HabitList& list, TickBook& book, Link kind, int64_t sessionStart, const tasks::DayContext& ctx,
                         const DayTotals& totals, uint32_t random) {
  if (!ctx.valid || kind == Link::None || kind == Link::Expense) return 0;  // Expenses: applyExpenseLinkedHabits
  const int64_t day = sessionDay(sessionStart, ctx.utcOffset);

  // Only the Habits of this kind; their ids are copied because ticking may rebuild the list.
  // Out of memory: nothing is ticked (no Tick was changed yet).
  const std::unique_ptr<IdSnapshot> ids = IdSnapshot::make(list, kind);
  if (!ids || ids->count == 0) return 0;

  uint32_t minutes = 0;
  uint32_t sessions = 0;
  const bool haveTotal = kind == Link::Reading ? (totals.readMinutes && totals.readMinutes(day, minutes))
                                               : (totals.focusCompleted && totals.focusCompleted(day, sessions));
  if (!haveTotal) return 0;

  book.resetFailure();
  const int64_t newest = book.newestDay(ctx.today);
  size_t ticked = 0;
  for (size_t n = 0; n < ids->count; ++n) {
    const std::string id(ids->ids[n], records::kIdLength);
    const Habit* h = list.find(id);
    if (h == nullptr) continue;
    book.resetFailure();
    const TickState state = book.state(id, day);
    if (book.readFailed()) continue;  // an unread state could hide an undone Tick: never auto-tick on it
    if (!shouldAutoTick(*h, minutes, sessions, state)) continue;
    if (setTick(list, book, id, day, true, true, ctx, newest, random + static_cast<uint32_t>(ticked)) ==
        TickResult::Ok) {
      ++ticked;
    }
  }
  return ticked;
}

size_t applyExpenseLinkedHabits(HabitList& list, TickBook& book, int64_t day, const tasks::DayContext& ctx,
                                uint32_t random) {
  if (!ctx.valid) return 0;
  const std::unique_ptr<IdSnapshot> ids = IdSnapshot::make(list, Link::Expense);  // copied: ticking may rebuild the list
  if (!ids || ids->count == 0) return 0;  // out of memory: nothing is ticked

  book.resetFailure();
  const int64_t newest = book.newestDay(ctx.today);
  size_t ticked = 0;
  for (size_t n = 0; n < ids->count; ++n) {
    const std::string id(ids->ids[n], records::kIdLength);
    const Habit* h = list.find(id);
    if (h == nullptr) continue;
    book.resetFailure();
    const TickState state = book.state(id, day);
    if (book.readFailed()) continue;  // an unread state could hide an undone Tick: never auto-tick on it
    // The Expense that was just saved is the one the Day needs.
    if (!shouldAutoTick(*h, 0, 0, state, kExpenseLinkAmount)) continue;
    if (setTick(list, book, id, day, true, true, ctx, newest, random + static_cast<uint32_t>(ticked)) ==
        TickResult::Ok) {
      ++ticked;
    }
  }
  return ticked;
}

}  // namespace habits
