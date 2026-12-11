#pragma once

#include <array>
#include <cstdint>
#include <string>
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

// The Today screen (#56): Today's Tasks with one-tap ticking, "+" quick add (title only, on-screen
// keyboard) and an "All open Tasks" view. The Task rules live in src/tasks (host-tested); this class
// only presents them. The screen allows auto-sleep (no preventAutoSleep override).
//
// Rows, top to bottom (see rebuildRows):
//   Habits (Today view only) | Overdue | Today (Pinned included) ending in Add a task | Done today | All open Tasks
//   | Reading stats  (#159: ledger sections, each heading with its count, a detail line under each Task)
// Tap a Task to tick it; long-press or swipe left (then tap the icon) for Pin / Repeat / Delete. Tap a recurring Task
// under Done to undo today's tick. Tap a Habit to tick today; tap the chevron at its right end for its calendar
// (HabitDetailActivity); long-press it or swipe it left and tap the icon for Calendar / Delete (Delete asks first).
// The Habits section (#158) comes first. Its heading row folds and opens it (tap, or select and Tick); the fold state
// is one saved setting (SETTINGS.habitsFolded), read on every rebuild, with no timer. Open: a row per Habit with its
// 7-Day dot strip (habits::weekStrip, the same as the web API) and streak, ending with "Add a habit" (name, how it is
// ticked, amount). Folded: one line with a dot per Habit (filled = ticked today) and the names still left today.
// Today view in portrait opens with the Planner header (#157): a slim header, the date block and a three-column
// stat strip (Tasks done/total, Overdue, Habits ticked/total). The counts come from the same rules as the rows below
// (tasks::plannerCounts) and are refreshed whenever the rows are rebuilt. Landscape (desk) keeps the plain list.
// The Day is re-checked on entry and before each tap, never on a timer (the screen must allow auto-sleep). Ticks are
// written only on a tap.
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
  size_t foldDots = 0;  // Habit dots on the folded line, set with the rows
  char sectionTitles[3][40] = {};  // "Overdue (2)", "Today (3)", "Done today (1)": the Task section headings
  tasks::PlannerCounts counts;  // the stat strip; set with the rows
  uint32_t readMinutesToday = 0;  // read with the Habit info, outside the render lock
  tasks::DayContext day;
  View view = View::Today;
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
