#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "records/PsramAllocator.h"
#include "records/Record.h"

// Task Records and the Today rules (GLOSSARY.md: Task, Today, Pinned, Day). Pure:
// no firmware headers, host-tested in test/tasks. The device screen, the web API and
// the Pomodoro Intent picker all go through this module.
//
// A Task is a Record of type "task", schema version 1:
//   {"id","t":"task","v":1,"c","u"[,"del"],"title":"...","due":"YYYY-MM-DD","done":true,"dt":<epoch>,"pin":true}
// A recurring Task is written "v":2 with "rep":{...} (see RepeatRule); v0.2 firmware shows it but won't edit it.
// A malformed "rep" reads as a plain Task. "due", "done", "dt" and "pin" are optional (absent = no due date, open, 0,
// not pinned). "due" is a local calendar day (the Day the owner means), not a UTC time. "dt" is the UTC epoch second
// the Task was last ticked done (0 or absent when unknown).
namespace tasks {

constexpr char kType[] = "task";
constexpr uint32_t kSchemaVersion = 2;  // 2 = the line carries a repeat rule; plain Tasks stay at 1
constexpr size_t kMaxTitleBytes = 200;  // longer titles are cut on a UTF-8 boundary
constexpr size_t kMaxOpenTasks = 500;   // #55: going over shows a message, never crashes
constexpr int kDoneVisibleDays = 30;    // done Tasks older than this are hidden on the device
constexpr size_t kMaxDoneShown = 50;    // the device lists at most this many done Tasks

// --- Days ---------------------------------------------------------------------------

// A Day is a count of local days since 1970-01-01 (the device's time zone). The offset is
// the zone's UTC offset in seconds at that moment (firmware: tm_gmtoff from localtime_r).
int64_t dayOf(int64_t utcEpoch, int32_t utcOffsetSeconds);

// "YYYY-MM-DD" <-> Day. parseDay rejects impossible dates (month 13, Feb 30).
bool parseDay(std::string_view text, int64_t& day);
std::string formatDay(int64_t day);
// True when formatDay(day) reads back through parseDay (years 0000-9999).
bool dayIsStorable(int64_t day);

// Calendar helpers on Days (the Habit calendar and Tick files use them). Months are 1..12.
void civilOfDay(int64_t day, int& year, int& month, int& dayOfMonth);
int64_t dayOfCivil(int year, int month, int dayOfMonth);
int monthLength(int year, int month);
int weekdayOfDay(int64_t day);  // Monday = 0 ... Sunday = 6

// What "today" is. `valid` is false while the clock was never set (records::clockIsSane):
// then no Task is overdue or due today and Today shows only Pinned Tasks.
struct DayContext {
  bool valid = false;
  int64_t today = 0;  // the Day
  int32_t utcOffset = 0;
  int64_t now = 0;  // UTC epoch seconds
};
DayContext makeDayContext(int64_t utcNow, int32_t utcOffsetSeconds);
// True when two contexts name a different Day (an unset clock counts as its own "no Day"). The Today
// screen compares a fresh context against the one it drew from instead of running a timer.
bool dayChanged(const DayContext& drawn, const DayContext& current);

// --- Repeat rules ---------------------------------------------------------------------

// A recurring Task rolls its due date forward when ticked (GLOSSARY.md: Repeat rule). JSON member "rep":
//   {"every":N} (1-365 days) | {"wd":[0,3]} (Mon = 0 ... Sun = 6) | {"md":31} (1-31, short months use the last day)
struct RepeatRule {
  enum class Kind : uint8_t { None, Every, Weekdays, MonthDay } kind = Kind::None;
  uint16_t every = 0;
  uint8_t weekdays = 0;  // bit 0 = Monday
  uint8_t monthDay = 0;
  bool active() const { return kind != Kind::None; }
};

// Leading and trailing JSON whitespace (space, tab, CR, LF) removed.
std::string_view trimJsonSpace(std::string_view text);

// False (and `out` untouched) for anything but exactly one well-formed, in-range rule object.
bool parseRepeat(std::string_view repJsonObject, RepeatRule& out);
std::string repeatJson(const RepeatRule& rule);  // "{}" for an inactive rule

// The device's Repeat menu (TasksActivity, hold a Task). Weekly and Monthly follow an anchor Day (the Task's due
// date, or today) unless the Task already repeats weekly on one day or monthly, whose day is kept.
enum class RepeatPreset : uint8_t { None, Daily, EveryN, Weekly, Workdays, ChooseDays, Monthly };
struct RepeatMenu {
  int weeklyDay = 0;                          // Mon = 0 ... Sun = 6
  int monthDay = 1;                           // 1-31
  RepeatPreset current = RepeatPreset::None;  // the row describing the Task's rule now
};
RepeatMenu repeatMenu(const RepeatRule& current, int64_t anchor);
// The rule a menu row sets. EveryN takes `value` days (1-365), ChooseDays a weekday mask (bit 0 = Mon);
// an out-of-range value gives an inactive rule.
RepeatRule presetRule(RepeatPreset preset, const RepeatMenu& menu, uint16_t value = 0);
bool sameRule(const RepeatRule& a, const RepeatRule& b);

// The first occurrence on or after `day` (`day` itself for Every and for an inactive rule).
int64_t firstOnOrAfter(const RepeatRule& rule, int64_t day);
// The first occurrence strictly after the later of `currentDue` and `today`. Missed occurrences collapse into one;
// Every counts from `currentDue`.
int64_t nextDue(const RepeatRule& rule, int64_t currentDue, int64_t today);

// --- The Task Record ------------------------------------------------------------------

// id and title live in PSRAM like the Records they come from (a list holds up to 500 of them).
struct Task {
  records::PsramString id;
  records::PsramString title;
  bool hasDue = false;
  int64_t due = 0;  // a Day, meaningful when hasDue
  bool done = false;
  int64_t doneAt = 0;  // UTC epoch seconds, 0 = unknown
  bool pinned = false;
  RepeatRule rep;  // active = recurring: ticking rolls `due` forward instead of marking it done
  // The state before the latest tick of a recurring Task, so the tick can be undone that Day ("pt", "pd", "pp").
  // Valid only while undoTick equals doneAt: an edit to the due date or rule, or an untick, sets "pt" to 0.
  int64_t undoTick = 0;
  bool undoHasDue = false;
  int64_t undoDue = 0;
  bool undoPinned = false;
  int64_t created = 0;
  int64_t updated = 0;
  uint32_t version = 1;
};

// False for a line that isn't a valid, live (not deleted) Task. A newer schema version still
// parses (the fields known today are read); the store refuses to overwrite it.
// \`outOfMemory\` (optional) is set when the line was valid but PSRAM ran out.
bool parseTask(std::string_view line, Task& out, bool* outOfMemory = nullptr);

using TaskVec = std::vector<Task, records::PsramAllocator<Task>>;

// A new Task line. The title is trimmed and cut to kMaxTitleBytes; an empty result is
// the caller's cue to refuse (see cleanTitle).
std::string cleanTitle(std::string_view title);
// An active `rep` writes the line at v2 (the rollback guard, see docs/adr/0001); the caller has set `due` for it.
std::string newTaskLine(std::string_view id, int64_t now, std::string_view cleanedTitle, bool hasDue, int64_t due,
                        bool pinned, const RepeatRule& rep = RepeatRule{});

// Edits that keep every other member (including ones newer firmware added) byte for byte.
// "u" never goes below `updatedFloor` (the stored one), so a clock set back cannot make a save look older.
std::string withDone(std::string_view line, bool done, int64_t now, int64_t updatedFloor = 0);
std::string withPinned(std::string_view line, bool pinned, int64_t now);
std::string withDue(std::string_view line, bool hasDue, int64_t due, int64_t now);

// Several edits to one Task in a single write (the web API). Unset members stay as they are.
struct TaskEdit {
  std::optional<std::string> title;  // already cleaned (cleanTitle), never empty
  std::optional<bool> done;
  std::optional<bool> pinned;
  bool setDue = false;  // true: replace the due date with hasDue / due
  bool hasDue = false;
  int64_t due = 0;  // a Day
  // Set a rule, or clear it with Kind::None (back to a plain Task, schema v1).
  std::optional<RepeatRule> rep;
  // Ticks a recurring Task: the caller also sets due / pin, this stamps "dt" without marking it done and saves
  // the due date and pin from before the tick (undo* below) so the tick can be undone today.
  bool stampTickTime = false;
  bool undoHasDue = false;
  int64_t undoDue = 0;
  bool undoPinned = false;
};
// `stamp` becomes "dt" when ticking and "u", which never drops below `updatedFloor` (a clock set back).
// Other members stay byte for byte.
std::string withEdit(std::string_view line, const TaskEdit& edit, int64_t stamp, int64_t updatedFloor = 0);
// Undoes the latest tick of a recurring Task: the due date and pin from before it, no tick time. `stamp` is "u".
std::string withUntick(std::string_view line, const Task& t, int64_t stamp);

// A recurring Task ticked today whose tick can still be undone. It shows under Done, not as open.
bool tickedToday(const Task& t, const DayContext& ctx);

// --- Today and the lists --------------------------------------------------------------

enum class Group : uint8_t { Overdue, DueToday, Pinned };

struct TodayRow {
  size_t index;  // into the Task vector given
  Group group;
};

// Today: open Tasks due today or earlier, plus Pinned ones. Order: overdue (oldest due first),
// due today, then Pinned (a Pinned Task that is also due today or overdue sits in that group).
// Ties go to the older Task. Done Tasks, and recurring ones ticked today, never appear. Without a valid clock:
// Pinned only.
std::vector<TodayRow> todayRows(std::span<const Task> tasks, const DayContext& ctx);

// All open Tasks: those with a due date first (soonest first), then the rest, oldest first. With a valid `ctx`,
// recurring Tasks ticked today are left out (they show under Done).
std::vector<size_t> allOpenRows(std::span<const Task> tasks, const DayContext& ctx = DayContext{});

// Done Tasks ticked within `withinDays` Days before today (0 = today only), plus recurring Tasks ticked today
// (tickedToday), newest first. At most kMaxDoneShown done Tasks; recurring Tasks ticked today are never cut. Tasks with
// an unknown tick time, or any Task without a valid clock, are left out.
std::vector<size_t> recentDoneRows(std::span<const Task> tasks, const DayContext& ctx, int withinDays);

size_t openCount(std::span<const Task> tasks);
inline bool canOpenAnother(size_t openTasks) { return openTasks < kMaxOpenTasks; }

}  // namespace tasks
