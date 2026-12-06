#pragma once

#include <cstdint>
#include <vector>

#include "activities/UiListActivity.h"
#include "tasks/TaskList.h"

// Picks the Intent of the next work phase (#60): type one line, or pick an open Task (Today's first).
// Optional: the Pomodoro screen starts a phase in one tap without ever opening this. The choice goes
// straight to the focus service, so there is no result to hand back.
class FocusIntentActivity final : public UiListActivity {
 public:
  FocusIntentActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;

 private:
  enum class RowKind : uint8_t { Type, None, Task };
  struct Row {
    RowKind kind;
    int16_t task;  // index into list.tasks() for RowKind::Task
  };
  static constexpr size_t kMaxTasksShown = 50;

  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;

  void rebuildRows();

  tasks::TaskList list;
  std::vector<Row> rows;
  std::vector<freeink::ui::ListItem> items;
};
