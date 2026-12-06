#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "records/Record.h"

// Task Records and the Today rules (GLOSSARY.md: Task, Today, Pinned, Day). Pure:
// no firmware headers, host-tested in test/tasks. The device screen, the web API and
// the Pomodoro Intent picker all go through this module.
//
// A Task is a Record of type "task", schema version 1:
//   {"id","t":"task","v":1,"c","u"[,"del"],"title":"...","due":"YYYY-MM-DD","done":true,"dt":<epoch>,"pin":true}
// "due", "done", "dt" and "pin" are optional (absent = no due date, open, 0, not pinned).
// "due" is a local calendar day (the Day the owner means), not a UTC time. "dt" is the
// UTC epoch second the Task was last ticked done (0 or absent when unknown).
namespace tasks {

constexpr char kType[] = "task";
constexpr uint32_t kSchemaVersion = 1;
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

// What "today" is. `valid` is false while the clock was never set (records::clockIsSane):
// then no Task is overdue or due today and Today shows only Pinned Tasks.
struct DayContext {
  bool valid = false;
  int64_t today = 0;  // the Day
  int32_t utcOffset = 0;
  int64_t now = 0;  // UTC epoch seconds
};
DayContext makeDayContext(int64_t utcNow, int32_t utcOffsetSeconds);

// --- The Task Record ------------------------------------------------------------------

struct Task {
  std::string id;
  std::string title;
  bool hasDue = false;
  int64_t due = 0;  // a Day, meaningful when hasDue
  bool done = false;
  int64_t doneAt = 0;  // UTC epoch seconds, 0 = unknown
  bool pinned = false;
  int64_t created = 0;
  int64_t updated = 0;
  uint32_t version = 1;
};

// False for a line that isn't a valid, live (not deleted) Task. A newer schema version still
// parses (the fields known today are read); the store refuses to overwrite it.
bool parseTask(std::string_view line, Task& out);

// A new Task line. The title is trimmed and cut to kMaxTitleBytes; an empty result is
// the caller's cue to refuse (see cleanTitle).
std::string cleanTitle(std::string_view title);
std::string newTaskLine(const std::string& id, int64_t now, std::string_view cleanedTitle, bool hasDue, int64_t due,
                        bool pinned);

// Edits that keep every other member (including ones newer firmware added) byte for byte.
std::string withDone(std::string_view line, bool done, int64_t now);
std::string withPinned(std::string_view line, bool pinned, int64_t now);
std::string withDue(std::string_view line, bool hasDue, int64_t due, int64_t now);

// --- Today and the lists --------------------------------------------------------------

enum class Group : uint8_t { Overdue, DueToday, Pinned };

struct TodayRow {
  size_t index;  // into the Task vector given
  Group group;
};

// Today: open Tasks due today or earlier, plus Pinned ones. Order: overdue (oldest due first),
// due today, then Pinned (a Pinned Task that is also due today or overdue sits in that group).
// Ties go to the older Task. Done Tasks never appear. Without a valid clock: Pinned only.
std::vector<TodayRow> todayRows(const std::vector<Task>& tasks, const DayContext& ctx);

// All open Tasks: those with a due date first (soonest first), then the rest, oldest first.
std::vector<size_t> allOpenRows(const std::vector<Task>& tasks);

// Done Tasks ticked within `withinDays` Days before today (0 = today only), newest first, at most
// kMaxDoneShown. Tasks with an unknown tick time, or any Task without a valid clock, are left out.
std::vector<size_t> recentDoneRows(const std::vector<Task>& tasks, const DayContext& ctx, int withinDays);

size_t openCount(const std::vector<Task>& tasks);
inline bool canOpenAnother(size_t openTasks) { return openTasks < kMaxOpenTasks; }

}  // namespace tasks
