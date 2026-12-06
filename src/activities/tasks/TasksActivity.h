#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "records/PsramAllocator.h"
#include "tasks/TaskList.h"

// The Today screen (#56): Today's Tasks with one-tap ticking, "+" quick add (title only, on-screen
// keyboard) and an "All open Tasks" view. The Task rules live in src/tasks (host-tested); this class
// only presents them. The screen allows auto-sleep (no preventAutoSleep override).
//
// Rows, top to bottom (see rebuildRows):
//   Add a task | [Habits section: #61] | Overdue / Today / Pinned Tasks | Done today | All open Tasks
//   | [Stats entry: #59]
// Tap a Task to tick it; long-press or swipe left (then tap the icon) for Pin / Delete. The Day is
// re-checked on entry and before each tap, never on a timer (the screen must allow auto-sleep).
class TasksActivity final : public UiListActivity {
 public:
  TasksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Today, AllOpen };
  enum class RowKind : uint8_t { Add, Task, Empty, OpenAll, BackToToday, Stats };
  struct Row {
    RowKind kind;
    int16_t task;  // index into list.tasks() for RowKind::Task
  };

  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
#if FREEINK_CAP_TOUCH
  // Swipe a Task row left, tap the revealed icon: the Pin / Delete menu (touch needs no long-press).
  bool canSwipeDelete(int index) const override;
  void swipeDelete(int index) override;
#endif
  bool handleCustomInput() override;
  void onBackButton() override;
  const char* headerTitle() const override;

  void refreshClock();
  // Re-reads the Day. If it changed since the rows were drawn, rebuilds and redraws and returns true:
  // the caller then ignores its tap. No timer: checked on entry and before each tap.
  bool dayRolledOver();
  void rebuildRows();
  void rebuildRowsLocked();
  void finishEdit();
  void addTask(const std::string& title);
  void toggleDone(int taskIndex);
  void showTaskMenu(int taskIndex);
  void showMessage(StrId message);
  void showResult(tasks::TaskList::Result result);
  void switchView(View next);

  tasks::TaskList list;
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
  std::vector<freeink::ui::ListItem, records::PsramAllocator<freeink::ui::ListItem>> items;
  char openAllValue[16] = {};
};
