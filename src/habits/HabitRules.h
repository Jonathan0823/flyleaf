#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "records/PsramAllocator.h"
#include "records/Record.h"
#include "tasks/TaskRules.h"

// Habit Records and the Linked Habit rules (GLOSSARY.md: Habit, Tick, Linked Habit). Pure: no firmware
// headers, host-tested in test/habits. Days are tasks::dayOf Days (local days since 1970).
//
// A Habit is a Record of type "habit", schema version 1:
//   {"id","t":"habit","v":1,"c","u"[,"del"],"title":"...","link":"read"|"focus"|"expense","n":<amount>,"best":<days>}
// "link" and "n" are present only on a Linked Habit: "read" = Reading Sessions reach n minutes in a Day,
// "focus" = n Focus Sessions completed in a Day, "expense" = the first Expense saved on a Day (n is always 1;
// firmware before 0.4 reads the unknown link as a plain Habit). "best" is the best streak so far (kept up to date when
// a Tick is saved or removed, so a long streak never needs a scan of the whole history).
namespace habits {

constexpr char kType[] = "habit";
constexpr uint32_t kSchemaVersion = 1;
constexpr size_t kMaxHabits = 20;  // #55: going over shows a message, never crashes
constexpr uint32_t kMaxReadMinutes = 600;
constexpr uint32_t kMaxFocusSessions = 20;
constexpr uint32_t kExpenseLinkAmount = 1;  // the threshold of an Expense link: fixed, not configurable

enum class Link : uint8_t { None, Reading, Focus, Expense };

struct Habit {
  records::PsramString id;
  records::PsramString title;
  Link link = Link::None;
  uint32_t amount = 0;  // minutes (Reading) or Focus Sessions (Focus); 0 when not linked
  uint32_t best = 0;    // best streak in Days
  int64_t created = 0;
  int64_t updated = 0;
  uint32_t version = 1;
};

using HabitVec = std::vector<Habit, records::PsramAllocator<Habit>>;

// A link choice is valid when it is None (amount ignored) or the amount is within 1..max for its kind.
bool validLink(Link link, uint32_t amount);

// False for a line that isn't a valid, live Habit. A newer schema version still parses.
// `outOfMemory` (optional) is set when the line was valid but PSRAM ran out.
bool parseHabit(std::string_view line, Habit& out, bool* outOfMemory = nullptr);

std::string newHabitLine(std::string_view id, int64_t now, std::string_view cleanedTitle, Link link, uint32_t amount);

// Several edits in one write (the web API). Other members stay byte for byte.
struct HabitEdit {
  std::optional<std::string> title;  // already cleaned (tasks::cleanTitle), never empty
  bool setLink = false;              // true: replace the link with link / amount
  Link link = Link::None;
  uint32_t amount = 0;
};
std::string withEdit(std::string_view line, const HabitEdit& edit, int64_t stamp);
std::string withBest(std::string_view line, uint32_t best, int64_t stamp);

// --- Days ------------------------------------------------------------------------------

// The first Day a Habit can be ticked for: the Day it was created. A Habit made while the clock was unset
// can only be ticked for `today`. The creation Day uses the UTC offset in force when the Habit was made.
int64_t startDay(const Habit& habit, int64_t today);

enum class EditCheck : uint8_t { Ok, ClockUnset, ClockBehind, Future, BeforeStart };
constexpr int64_t kNoDay = INT64_MIN;
// TickBook::newestDay could not read every month it needs: edits are refused until it can.
constexpr int64_t kNewestUnknown = INT64_MAX;
// May a Tick for `day` be added or removed? ClockUnset: never record without a date (ask for it).
// ClockBehind: the clock is earlier than the newest Tick on file (`newestTickDay`, kNoDay = none), so
// today is not trustworthy. Future Days and Days before the Habit was created can't be edited.
EditCheck canEditDay(const tasks::DayContext& ctx, int64_t day, int64_t startDay, int64_t newestTickDay);

// --- Linked Habits -----------------------------------------------------------------------

// State of the Tick for one Habit and Day. UndoneAuto: an automatic Tick the owner took back; it holds
// for that Day. A manual Tick that was taken back counts as None.
enum class TickState : uint8_t { None, Live, UndoneAuto };

// The Day a session belongs to: the Day it started in (a session over midnight counts for the Day before), by the
// UTC offset in force when it started.
int64_t sessionDay(int64_t sessionStart);

// True when a Linked Habit's Day total reaches its amount. `readMinutes` / `focusCompleted` / `expenseCount` are
// the Day's totals (expenseCount: Expenses saved on that Day).
bool linkedMet(const Habit& habit, uint32_t readMinutes, uint32_t focusCompleted, uint32_t expenseCount = 0);

// Tick automatically? Only when the total is reached, no Tick exists, and the owner didn't take one back.
bool shouldAutoTick(const Habit& habit, uint32_t readMinutes, uint32_t focusCompleted, TickState state,
                    uint32_t expenseCount = 0);

}  // namespace habits
