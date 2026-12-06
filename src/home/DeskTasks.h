#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "tasks/TaskList.h"

// The desk Home's Today block (#58): up to two of Today's Tasks, as plain strings the screen can draw without
// touching the Task list. Firmware glue over the host-tested rules (tasks::todayRows); the loop task owns it.
//
// The Tasks file is read when Home is entered and again only when the Day changes (checked on the Home's existing
// minute redraw, never on a timer), or after a Task is ticked. Home allows auto-sleep the whole time.
class DeskTasks {
 public:
  static constexpr int kMax = 2;

  struct Row {
    std::string id;
    std::string title;
    std::string due;  // "Fri 4 Dec", or "Pinned" for a Pinned Task without a due date; empty otherwise
    bool overdue = false;
  };

  DeskTasks();

  // Reads the Tasks file and picks the rows. A file that cannot be read leaves no rows (Home shows the book).
  void load();
  // True when the local Day (or the clock being set at all) differs from the one the rows were picked for.
  bool dayChanged() const;
  // Ticks the Task in slot `slot` (one write), then picks the rows again. False when there was nothing to tick
  // or the write failed.
  bool tick(int slot);

  int count() const { return shown; }
  const Row& row(const int slot) const { return rows[slot]; }

 private:
  void refreshDay();
  void pick();  // under the render lock: the screen reads the rows

  tasks::TaskList list;
  tasks::DayContext day;
  std::array<Row, kMax> rows;
  int shown = 0;
};
