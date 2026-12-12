#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "tasks/TaskList.h"
#include "tasks/TaskTickNotice.h"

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
  enum class TickResult { Ticked, Ignored, Failed };
  // Ticks the Task in slot `slot` (one write), then picks the rows again. Ignored when the slot is empty or the
  // screen has not shown the current rows yet: checkboxes route by slot, so a tap on a stale screen would tick
  // whichever Task moved into it. Failed when the write failed.
  TickResult tick(int slot);
  // The render task calls this (under the render lock) once the current rows are on screen.
  void markDrawn() { drawnCurrent = true; }

  int count() const { return shown; }
  const Row& row(const int slot) const { return rows[slot]; }
  // The one-line message the last tick left ("Next: Fri 4 Dec" after a recurring Task rolled, or the reason it failed),
  // handed over once; empty when there is none. Called by the render task (it holds the lock).
  std::string takeNotice();

 private:
  void refreshDay();
  // Picks the rows and leaves `tickText` (the tick's message, empty for none) for the render that shows them. Takes the
  // render lock itself: the screen reads both.
  void pick(std::string tickText = {});

  tasks::TaskList list;
  tasks::DayContext day;
  std::array<Row, kMax> rows;
  std::string notice;  // written under the render lock
  int shown = 0;
  bool drawnCurrent = false;  // false from pick() until the screen shows the rows
};
