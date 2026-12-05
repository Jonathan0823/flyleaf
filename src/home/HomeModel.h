#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "devicemode/DeviceMode.h"
#include "focus/FocusSession.h"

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
  Transfer,
  Settings,
  ToggleMode,
  Opds,
  Plugins,
};

enum class Tile : uint8_t { Library, Files, Transfer, Settings, DeskMode, HandheldMode, Opds, Plugins, Tasks };

enum class PomodoroKind : uint8_t { Ready, Working, WorkPaused, Break, BreakPaused, WorkEnded, BreakEnded };
enum class PomodoroCommand : uint8_t { Start, Pause, Resume, StartBreak, StartWork };

// The inputs. Every field has a safe default so a test only sets what it cares about.
struct Inputs {
  // DeviceMode::requested(): the toggle tile offers the other mode.
  DeviceModeKind requestedMode = DeviceModeKind::Handheld;

  struct Book {
    bool present = false;
    std::string_view title;  // borrowed: the caller keeps the text alive while the model is used
    std::string_view author;
    int progressPercent = -1;  // 0..100, -1 when unknown
  } book;

  // Plugins is global opt-in; OPDS needs a configured server.
  bool hasPlugins = false;
  bool hasOpds = false;

  struct Time {
    bool known = false;  // trusted clock set
    int hour = 0;        // 0..23, local
    int minute = 0;
    int year = 0;     // full year
    int month = 1;    // 1..12
    int day = 1;      // 1..31
    int weekday = 0;  // 0 = Sunday
    bool use12h = false;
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
  char digits[6] = "--:--";  // "10:42"; 12-hour mode drops the leading zero: "9:05"
  char suffix[3] = "";       // "AM" / "PM" in 12-hour mode, else empty
  int minuteOfDay = -1;      // changes once a minute; the redraw trigger
  int weekday = -1;          // 0 = Sunday, -1 unknown
  int month = 0;             // 1..12, 0 unknown
  int day = 0;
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
  int minutes = 0;            // Ready: the work length; running or paused: minutes left, rounded up
  int progressPermille = -1;  // elapsed share of the phase, -1 when there is no bar
  // UTC epoch the running phase ends, for "ends 11:07"; 0 (omit it) unless a phase is running and the clock is set.
  int64_t endEpoch = 0;
};

struct TileView {
  Tile tile = Tile::Library;
  Action action = Action::Library;
  // A dimmed placeholder (desk Tasks, "coming in v0.2"): drawn grayed, no action, not a focus stop.
  bool enabled = true;
};

class HomeModel {
 public:
  // Library, Files, Transfer, Settings, the mode toggle, then one library slot. The grid is 3x2.
  static constexpr int kMaxTiles = 6;
  // Book card, Pomodoro bar, Pomodoro button, then the tiles.
  static constexpr int kMaxFocus = 3 + kMaxTiles;

  ClockView clock;
  BatteryView battery;
  BookCardView book;
  PomodoroView pomodoro;
  std::array<TileView, kMaxTiles> tiles{};
  int tileCount = 0;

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

// Handheld launcher (design B): Library, Files, Transfer, Settings, the mode toggle, then the library slot.
HomeModel buildHandheld(const Inputs& in);

// Desk Home (design D2, the approved mockup in issue #41): Library, Files, Transfer (in place of the
// v0.2 Tasks placeholder, owner decision 2026-12-05), Settings, the library slot when Plugins or OPDS is
// available, then the mode toggle last. Same clock, battery, book, Pomodoro and focus rules as buildHandheld().
HomeModel buildDesk(const Inputs& in);

}  // namespace homemodel
