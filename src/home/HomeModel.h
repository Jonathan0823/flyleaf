#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "devicemode/DeviceMode.h"
#include "focus/FocusSession.h"
#include "util/ClockText.h"

// Pure Home model: plain inputs in, what Home shows out. No I/O, no firmware headers, no
// strings from the translation table (views carry ids and numbers; the renderer owns
// wording). The handheld launcher and the desk Home (both drawn by FlyleafHomeUi) are two outputs
// of the same Inputs: buildHandheld() and buildDesk() share the clock, battery, book and Pomodoro views
// and differ only in the tile set.
namespace homemodel {

// What a touch or Confirm on a Home element does. Rendering and input both speak this.
enum class Action : uint8_t {
  None,
  OpenBook,         // Continue reading card with a current book: open it in the reader
  ChooseBook,       // Continue reading card without a book: open the Library
  PomodoroPrimary,  // the action button inside the Pomodoro bar (see PomodoroView::primary)
  PomodoroOpen,     // the bar body: open the Pomodoro screen (its own button focus stop)
  Library,
  Files,
  Connect,
  Settings,
  ToggleMode,
  Expenses,   // the Expenses tile: open the Expenses screen
  Tasks,      // the Today tile, or a desk Today row's title or label: open the Today screen
  TickTask1,  // the desk Today row's checkbox: tick that Task
  TickTask2,
};

// DeskMode and HandheldMode are not grid tiles: they name the handheld header's mode icon (the mode it switches to).
enum class Tile : uint8_t { Library, Files, Connect, Settings, DeskMode, HandheldMode, Tasks, Expenses };

enum class PomodoroKind : uint8_t { Ready, Working, WorkPaused, Break, BreakPaused, WorkEnded, BreakEnded };
enum class PomodoroCommand : uint8_t { Start, Pause, Resume, StartBreak, StartWork };

// The inputs. Every field has a safe default so a test only sets what it cares about.
struct Inputs {
  // DeviceMode::requested(): the mode icon offers the other mode.
  DeviceModeKind requestedMode = DeviceModeKind::Handheld;

  struct Book {
    bool present = false;
    std::string_view title;  // borrowed: the caller keeps the text alive while the model is used
    std::string_view author;
    int progressPercent = -1;  // 0..100, -1 when unknown
  } book;

  // The Tasks Today has, first rows first: shown on the desk Home in place of the book while there are any.
  // Only the first kDeskTasks are used. The caller keeps the text alive while the model is used.
  struct TodayTask {
    std::string_view title;
    std::string_view due;  // already formatted ("Fri 4 Dec"); empty without a due date
    bool overdue = false;
  };
  int todayTaskCount = 0;
  std::array<TodayTask, 2> todayTasks{};

  struct Time {
    bool known = false;  // trusted clock set
    int hour = 0;        // 0..23, local
    int minute = 0;
    int year = 0;     // full year
    int month = 1;    // 1..12
    int day = 1;      // 1..31
    int weekday = 0;  // 0 = Sunday
    bool use12h = false;
    const char* am = "AM";  // 12-hour suffixes, translated by the caller
    const char* pm = "PM";
  } time;

  int batteryPercent = -1;  // 0..100, -1 unknown
  bool charging = false;    // USB power connected

  struct Focus {
    FocusSession::Phase phase = FocusSession::Phase::Idle;
    FocusSession::Status status = FocusSession::Status::AwaitingNext;
    int64_t remainingSeconds = 0;  // of the running or paused phase
    uint16_t workMinutes = FocusSession::kDefaultWorkMinutes;
    uint16_t breakMinutes = FocusSession::kDefaultBreakMinutes;
    bool clockSet = true;      // a focus session needs the trusted clock
    int64_t phaseSeconds = 0;  // length of the running or paused phase; 0 falls back to the configured lengths
    int64_t endEpoch = 0;      // UTC epoch the running phase ends (FocusSession::endTime()); 0 when unknown
  } focus;
};

struct ClockView {
  bool known = false;
  char digits[6] = "--:--";                      // "10:42"; 12-hour mode drops the leading zero: "9:05"
  char suffix[clocktext::kClockTextBytes] = "";  // "AM" / "PM" (translated) in 12-hour mode, else empty
  int minuteOfDay = -1;                          // changes once a minute; the redraw trigger
  int weekday = -1;                              // 0 = Sunday, -1 unknown
  int month = 0;                                 // 1..12, 0 unknown
  int day = 0;
  int year = 0;  // full year, 0 unknown
};

struct BatteryView {
  bool known = false;
  int percent = 0;
  bool charging = false;  // draws the bolt; only set when the level is known
};

struct BookCardView {
  bool present = false;
  Action action = Action::ChooseBook;  // OpenBook with a book, else ChooseBook
  std::string_view title;              // borrowed from Inputs::Book
  std::string_view author;
  int progressPercent = -1;  // no bar when -1
};

struct PomodoroView {
  PomodoroKind kind = PomodoroKind::Ready;
  PomodoroCommand primary = PomodoroCommand::Start;
  bool inverted = false;  // a running phase draws the bar white on black
  bool clockMissing = false;
  int minutes =
      0;  // Ready: the work length; running or paused: minutes left, rounded up; ended: the next phase's length
  int progressPermille = -1;  // elapsed share of the phase, -1 when there is no bar
  // UTC epoch the running phase ends, for "ends 11:07"; 0 (omit it) unless a phase is running and the clock is set.
  int64_t endEpoch = 0;
};

// One Task row of the desk Home's Today block.
struct TaskRowView {
  std::string_view title;
  std::string_view due;
  bool overdue = false;
  Action tick = Action::TickTask1;  // the checkbox
};

struct TileView {
  Tile tile = Tile::Library;
  Action action = Action::Library;
  // A tile without an action is drawn grayed and is not a focus stop.
  bool enabled = true;
};

class HomeModel {
 public:
  // Library, Files, Connect, Today, Expenses and Settings. The grid is 3x2; the mode toggle is a header icon.
  static constexpr int kMaxTiles = 6;
  // The desk Home's Today block shows at most this many Tasks.
  static constexpr int kDeskTasks = 2;
  // Book card, Pomodoro bar, Pomodoro button, the tiles, then the handheld mode icon.
  static constexpr int kMaxFocus = 4 + kMaxTiles;

  ClockView clock;
  BatteryView battery;
  BookCardView book;
  PomodoroView pomodoro;
  // Desk only: the Today block that replaces the reading block while Today has Tasks.
  std::array<TaskRowView, kDeskTasks> deskTasks{};
  int deskTaskCount = 0;
  std::array<TileView, kMaxTiles> tiles{};
  int tileCount = 0;
  // Handheld only: the header icon that runs Action::ToggleMode, drawn as the mode it switches to.
  Tile modeToggle = Tile::DeskMode;

  // Button navigation order. Index 0 (the book card) is the default selection.
  std::array<Action, kMaxFocus> focus{};
  int focusCount = 0;

  Action focusAt(int index) const { return index >= 0 && index < focusCount ? focus[index] : Action::None; }
  // -1 when the action is not a focus stop.
  int focusIndexOf(Action action) const;

  // What the screen shows changed only when this changes: minute of day, Pomodoro state and
  // minutes left. Battery and seconds are deliberately excluded so a redraw happens at most once
  // a minute from the clock alone.
  uint32_t contentKey() const;
};

// Which command the Pomodoro button runs for a session in this state.
PomodoroCommand pomodoroCommandFor(FocusSession::Phase phase, FocusSession::Status status);

// Handheld launcher (design B): Library, Files, Connect, Today, Expenses, Settings, and the mode toggle as a header
// icon (the last button stop, like the desk Home's Home icon).
HomeModel buildHandheld(const Inputs& in);

// Desk Home (design M2, issue #52): a big clock and one info column, no tiles. Button order: the Pomodoro
// command (default), the book (or, while Today has Tasks, each Task's checkbox then the Today block), then the
// Expenses link, then the Home icon (back to handheld mode). Same clock, battery, book and Pomodoro views as
// buildHandheld().
HomeModel buildDesk(const Inputs& in);

}  // namespace homemodel
