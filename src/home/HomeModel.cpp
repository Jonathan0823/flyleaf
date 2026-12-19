#include "HomeModel.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace homemodel {

namespace {

void buildClock(const Inputs::Time& t, ClockView& out) {
  if (!t.known) return;
  const int hour = std::clamp(t.hour, 0, 23);
  const int minute = std::clamp(t.minute, 0, 59);
  out.known = true;
  out.minuteOfDay = hour * 60 + minute;
  out.weekday = std::clamp(t.weekday, 0, 6);
  out.month = std::clamp(t.month, 1, 12);
  out.day = std::clamp(t.day, 1, 31);
  out.year = std::max(t.year, 0);
  if (t.use12h) {
    snprintf(out.digits, sizeof(out.digits), "%d:%02d", clocktext::hourTo12(hour), minute);
    const char* suffix = hour >= 12 ? t.pm : t.am;
    // A suffix too long for the view is dropped, never cut (as format12Hour refuses it).
    if (suffix != nullptr && strlen(suffix) < sizeof(out.suffix)) memcpy(out.suffix, suffix, strlen(suffix) + 1);
  } else {
    snprintf(out.digits, sizeof(out.digits), "%02d:%02d", hour, minute);
  }
}

int minutesLeft(int64_t remainingSeconds) {
  if (remainingSeconds <= 0) return 0;
  return static_cast<int>((remainingSeconds + 59) / 60);
}

void buildPomodoro(const Inputs::Focus& f, PomodoroView& out) {
  out.primary = pomodoroCommandFor(f.phase, f.status);
  if (f.phase == FocusSession::Phase::Idle) {
    out.kind = PomodoroKind::Ready;
    out.minutes = f.workMinutes;
    out.clockMissing = !f.clockSet;
    return;
  }
  const bool work = f.phase == FocusSession::Phase::Work;
  if (f.status == FocusSession::Status::AwaitingNext) {
    out.kind = work ? PomodoroKind::WorkEnded : PomodoroKind::BreakEnded;
    out.minutes = work ? f.breakMinutes : f.workMinutes;  // the next phase's length
    return;
  }
  const bool running = f.status == FocusSession::Status::Running;
  if (work) {
    out.kind = running ? PomodoroKind::Working : PomodoroKind::WorkPaused;
  } else {
    out.kind = running ? PomodoroKind::Break : PomodoroKind::BreakPaused;
  }
  out.inverted = running;
  if (running && f.clockSet && f.endEpoch > 0) out.endEpoch = f.endEpoch;
  out.minutes = minutesLeft(f.remainingSeconds);
  const int64_t total =
      f.phaseSeconds > 0 ? f.phaseSeconds : static_cast<int64_t>(work ? f.workMinutes : f.breakMinutes) * 60;
  if (total > 0) {
    const int64_t remaining = std::clamp<int64_t>(f.remainingSeconds, 0, total);
    out.progressPermille = static_cast<int>((total - remaining) * 1000 / total);
  }
}

Action actionForTile(Tile tile) {
  switch (tile) {
    case Tile::Library:
      return Action::Library;
    case Tile::Files:
      return Action::Files;
    case Tile::Connect:
      return Action::Connect;
    case Tile::Settings:
      return Action::Settings;
    case Tile::DeskMode:
    case Tile::HandheldMode:
      return Action::ToggleMode;
    case Tile::Tasks:
      return Action::Tasks;
    case Tile::Expenses:
      return Action::Expenses;
  }
  return Action::None;
}

void addTile(HomeModel& model, const Tile tile) {
  if (model.tileCount >= HomeModel::kMaxTiles) return;
  const Action action = actionForTile(tile);
  model.tiles[model.tileCount++] = TileView{tile, action, action != Action::None};
}

Tile modeToggleTile(const Inputs& in) {
  return in.requestedMode == DeviceModeKind::Desk ? Tile::HandheldMode : Tile::DeskMode;
}

// Everything the two Home forms share, tiles and focus order excluded.
HomeModel buildCommon(const Inputs& in) {
  HomeModel model;
  buildClock(in.time, model.clock);
  if (in.batteryPercent >= 0) {
    model.battery.known = true;
    model.battery.percent = std::min(in.batteryPercent, 100);
    model.battery.charging = in.charging;
  }

  model.book.present = in.book.present;
  model.book.action = in.book.present ? Action::OpenBook : Action::ChooseBook;
  if (in.book.present) {
    model.book.title = in.book.title;
    model.book.author = in.book.author;
    model.book.progressPercent = in.book.progressPercent < 0 ? -1 : std::min(in.book.progressPercent, 100);
  }

  buildPomodoro(in.focus, model.pomodoro);
  return model;
}

// Button order: book card, Pomodoro bar (opens the screen), Pomodoro button (runs the command), every enabled tile,
// then the header's mode icon.
void buildFocus(HomeModel& model) {
  model.focus[model.focusCount++] = model.book.action;
  model.focus[model.focusCount++] = Action::PomodoroOpen;
  model.focus[model.focusCount++] = Action::PomodoroPrimary;
  for (int i = 0; i < model.tileCount; ++i) {
    if (model.tiles[i].enabled) model.focus[model.focusCount++] = model.tiles[i].action;
  }
  model.focus[model.focusCount++] = Action::ToggleMode;
}

}  // namespace

PomodoroCommand pomodoroCommandFor(FocusSession::Phase phase, FocusSession::Status status) {
  if (phase == FocusSession::Phase::Idle) return PomodoroCommand::Start;
  switch (status) {
    case FocusSession::Status::Running:
      return PomodoroCommand::Pause;
    case FocusSession::Status::Paused:
      return PomodoroCommand::Resume;
    case FocusSession::Status::AwaitingNext:
      return phase == FocusSession::Phase::Work ? PomodoroCommand::StartBreak : PomodoroCommand::StartWork;
  }
  return PomodoroCommand::Start;
}

int HomeModel::focusIndexOf(const Action action) const {
  const auto end = focus.begin() + focusCount;
  const auto it = std::find_if(focus.begin(), end, [action](const Action a) { return a == action; });
  return it == end ? -1 : static_cast<int>(it - focus.begin());
}

uint32_t HomeModel::contentKey() const {
  // Minute of day is 0..1439 or -1; Pomodoro kind, command and minutes left (0..120) are small.
  uint32_t key = static_cast<uint32_t>(clock.minuteOfDay + 1);
  key = key * 8 + static_cast<uint32_t>(pomodoro.kind);
  key = key * 8 + static_cast<uint32_t>(pomodoro.primary);
  key = key * 256 + static_cast<uint32_t>(std::clamp(pomodoro.minutes, 0, 255));
  key = key * 4 + static_cast<uint32_t>(deskTaskCount);
  return key;
}

HomeModel buildHandheld(const Inputs& in) {
  HomeModel model = buildCommon(in);
  // The grid: Library, Files, Connect / Today, Expenses, Settings. Plugins and OPDS live in the Library screen; the
  // mode toggle is a header icon.
  addTile(model, Tile::Library);
  addTile(model, Tile::Files);
  addTile(model, Tile::Connect);
  addTile(model, Tile::Tasks);
  addTile(model, Tile::Expenses);
  addTile(model, Tile::Settings);
  model.modeToggle = modeToggleTile(in);
  buildFocus(model);
  return model;
}

HomeModel buildDesk(const Inputs& in) {
  HomeModel model = buildCommon(in);
  // M2 has no tiles: the Home icon switches to the handheld launcher, which has them all.
  model.focus[model.focusCount++] = Action::PomodoroPrimary;
  // Today's Tasks take the reading block's place while there are any: one stop per checkbox, then the block.
  const int shown = std::clamp(in.todayTaskCount, 0, HomeModel::kDeskTasks);
  for (int i = 0; i < shown; ++i) {
    const Inputs::TodayTask& task = in.todayTasks[i];
    model.deskTasks[i] =
        TaskRowView{task.title, task.due, task.overdue, i == 0 ? Action::TickTask1 : Action::TickTask2};
    model.focus[model.focusCount++] = model.deskTasks[i].tick;
  }
  model.deskTaskCount = shown;
  model.focus[model.focusCount++] = shown > 0 ? Action::Tasks : model.book.action;
  // Expenses has no desk tile (#64): a text link reached by button and touch, just before the Home icon.
  model.focus[model.focusCount++] = Action::Expenses;
  model.focus[model.focusCount++] = Action::ToggleMode;
  return model;
}

}  // namespace homemodel
