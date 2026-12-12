#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "habits/HabitDraft.h"
#include "habits/HabitList.h"
#include "habits/HabitTicker.h"
#include "habits/HabitWeek.h"
#include "habits/TickLog.h"
#include "records/PsramAllocator.h"
#include "tasks/PlannerStats.h"
#include "tasks/TaskLedger.h"
#include "tasks/TaskList.h"

// The Today screen: Habits (foldable), then the Task ledger (Overdue, Today, Done today) and "All open Tasks".
// Tap a row to tick it; long-press or swipe left for its menu; tap a Habit's chevron for its calendar. The Planner
// header (date block and stat strip) shows in portrait. The Day is re-checked on entry and before each tap, never on
// a timer, so the screen allows auto-sleep.
class TasksActivity final : public UiListActivity {
 public:
  TasksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Today, AllOpen };
  enum class RowKind : uint8_t {
    Add,
    Task,
    HabitsHeader,
    HabitsFolded,
    Habit,
    AddHabit,
    Empty,
    OpenAll,
    BackToToday,
    Stats
  };
  // A row with a long-press menu (Pin / Repeat / Delete, or Calendar / Delete).
  static bool hasMenu(RowKind kind) { return kind == RowKind::Task || kind == RowKind::Habit; }
  // The Task section headings, in screen order; kSectionCount sizes their text.
  enum Section : size_t { kOverdueSection, kTodaySection, kDoneSection, kSectionCount };
  struct Row {
    RowKind kind;
    int16_t task;  // index into list.tasks() for RowKind::Task, into habitList.habits() for RowKind::Habit
  };
  struct HabitInfo {
    bool ticked = false;
    uint32_t streak = 0;
    std::array<bool, habits::kWeekDays> week{};  // oldest first, today last
  };

  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
#if FREEINK_CAP_TOUCH
  // Swipe a Task or Habit row left, tap the revealed icon: the same menu as a long-press (touch needs no long-press).
  bool canSwipeDelete(int index) const override;
  void swipeDelete(int index) override;
  bool swipeRevealMenu(int index) const override { return canSwipeDelete(index); }  // Pin / Repeat / Delete, etc.
#endif
  bool handleCustomInput() override;
  void drawOverlay() override;
  void drawWeekCaption(const freeink::ui::Rect& rect, int cy, bool ink);
  // Touch only: a tap on a Habit row's right-hand chevron zone opens its calendar instead of ticking it.
  bool handleChevronTap();
  void onBackButton() override;
  const char* headerTitle() const override;
  void drawChrome() override;
  // True when the Planner header is shown: Today view, portrait.
  bool plannerShown() const;
  void drawPlanner(int top) const;

  void refreshClock();
  // Re-reads the Day. If it changed since the rows were drawn, rebuilds and redraws and returns true:
  // the caller then ignores its tap. No timer: checked on entry and before each tap.
  bool dayRolledOver();
  void rebuildRows();
  void rebuildRowsLocked();
  // Under the lock: drop the rows (they point into the lists) so they can be reloaded outside it.
  void dropRowsLocked();
  void finishEdit();
  void addTask(const std::string& title);
  void toggleDone(int taskIndex);
  void showTaskMenu(int taskIndex);
  // Repeat (#63 follow-up): the rule presets, then for "Every N days" a number and for "Choose days" a checklist.
  void showRepeatMenu(const std::string& id);
  void askEveryN(const std::string& id, int initialDays);
  void askWeekdays(const std::string& id, uint8_t initialMask);
  void applyRepeat(const std::string& id, const tasks::RepeatRule& rule);
  void showMessage(StrId message);
  void showMessageText(const char* text);
  void showResult(tasks::TaskList::Result result);
  void switchView(View next);

  // Habits (#61). Edits run under the render lock like the Task edits; files are read outside it.
  void refreshHabitInfo();  // today's Tick and streak per Habit, from the cached month files (never under the lock)
  void toggleHabit(int habitIndex);
  void toggleHabitsFold();  // saves the setting, then rebuilds the rows under the lock (no file reads)
  void openHabit(int habitIndex);
  void showHabitMenu(int habitIndex);
  void confirmDeleteHabit(const std::string& id, const std::string& title);
  void deleteHabit(const std::string& id);
  int habitIndexOf(const std::string& id) const;  // -1 when it is gone
  void showHabitListResult(habits::HabitList::Result result);
  void reloadHabits();
  void showHabitResult(habits::TickResult result);
  void askHabitName();
  void askHabitLink(const std::string& habitName);
  void askHabitAmount(const std::string& habitName, habits::LinkChoice choice);
  void createHabit(const std::string& habitName, habits::LinkChoice choice, uint32_t amount);

  tasks::TaskList list;
  habits::HabitList habitList;
  habits::TickLog tickLog;
  habits::TickBook tickBook;
  HabitInfo habitInfo[habits::kMaxHabits];
  int64_t newestTick = habits::kNoDay;  // newest Tick Day on file, for the "clock is behind" check
  int64_t newestTickFor = INT64_MIN;    // the Day newestTick was read for (read again only on a new Day)
  bool habitsLoaded = false;
  struct HabitLine {
    int left = 0;          // from the row's left edge
    int centerOffset = 0;  // from the row's middle to the line's middle
  };
  HabitLine habitLine;                         // the dots and streak line of a Habit row, set with the list props
  size_t foldDots = 0;                         // Habit dots on the folded line, set with the rows
  char sectionTitles[kSectionCount][40] = {};  // "Overdue", "Today", "Done today": the Task section headings
  char sectionCounts[kSectionCount][12] = {};  // "2", "3", "1": each heading's count, drawn at its right
  tasks::PlannerCounts counts;                 // the stat strip; set with the rows
  uint32_t readMinutesToday = 0;               // read with the Habit info, outside the render lock
  tasks::DayContext day;
  // Workspace for the folded Habits line, built under the render lock with the rows (kept off the stack).
  struct FoldedSummary {
    std::array<std::string_view, habits::kMaxHabits> titles{};
    std::array<bool, habits::kMaxHabits> tickedToday{};
    char left[128] = {};  // the names still left today, cut with an ellipsis
    char text[192] = {};  // "<names> left" or the all-done label
  };
  FoldedSummary foldedSummary;
  tasks::DayContext infoFor;  // the Day habitInfo and readMinutesToday were read for
  bool infoStale = false;     // the rows were built for a later Day than infoFor: finishEdit() reads it again
  View view = View::Today;
  bool selectionShown = true;  // false on touch boards until Up or Down is pressed (set in onEnter)
  OptionPopup optionPopup;
  bool outOfMemoryShown = false;
  bool rowsOutOfMemory = false;

  // Row storage. Pointers inside `items` point into `subtitles` and the Task titles, so all of it is
  // rebuilt together under the render lock and `subtitles` is sized before `items` is filled.
  // In PSRAM (up to ~500 Tasks); sized with a probe first because a failed allocation would abort.
  std::vector<Row, records::PsramAllocator<Row>> rows;
  std::vector<records::PsramString, records::PsramAllocator<records::PsramString>> subtitles;
  // Row labels that differ from the Task title (a recurring Task shows a marker first); empty otherwise.
  std::vector<records::PsramString, records::PsramAllocator<records::PsramString>> labels;
  std::vector<freeink::ui::ListItem, records::PsramAllocator<freeink::ui::ListItem>> items;
  char openAllValue[16] = {};
};
