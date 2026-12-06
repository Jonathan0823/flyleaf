#include "TasksActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "HabitDetailActivity.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "habits/HabitStreak.h"
#include "reading/ClockHint.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"

namespace fui = freeink::ui;
using tasks::Group;
using TaskResult = tasks::TaskList::Result;

namespace {
constexpr size_t kMaxTitleChars = 120;

const char* groupHeading(Group group) {
  switch (group) {
    case Group::Overdue:
      return tr(STR_TASKS_OVERDUE);
    case Group::DueToday:
      return tr(STR_TASKS_TODAY);
    case Group::Pinned:
      return tr(STR_TASKS_PINNED);
  }
  return nullptr;
}

// Room for `count` elements in `v`, probed first: a failed allocation inside the vector would abort.
template <typename V>
bool reserveChecked(V& v, size_t count) {
  if (v.capacity() >= count) return true;
  if (!records::psram::canAllocate(count * sizeof(typename V::value_type))) return false;
  v.reserve(count);
  return true;
}
}  // namespace

TasksActivity::TasksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Tasks", renderer, mappedInput, /*wantsTouchLongPress=*/true),
      list(records::SdRecordIo::instance()),
      habitList(records::SdRecordIo::instance()),
      tickLog(records::SdRecordIo::instance()),
      tickBook(tickLog) {}

void TasksActivity::onEnter() {
  UiListActivity::onEnter();
  view = View::Today;
  const bool ok = list.load();
  // Habits are reread on every entry: the web page may have changed them while Transfer was open.
  habitsLoaded = habitList.load();
  tickBook.clear();
  newestTickFor = INT64_MIN;
  rebuildRows();
  if (!ok) {
    LOG_ERR("TASKS", "Could not read the Tasks file");
    showMessage(StrId::STR_TASKS_LOAD_FAILED);
  } else if (!habitsLoaded) {
    LOG_ERR("TASKS", "Could not read the Habits file");
    showMessage(StrId::STR_HABITS_LOAD_FAILED);
  }
  requestUpdate();
}

const char* TasksActivity::headerTitle() const {
  return view == View::Today ? tr(STR_HOME_TASKS) : tr(STR_TASKS_ALL_OPEN);
}

void TasksActivity::refreshClock() {
  // FocusService::now() is the trusted clock (0 until it is set); localtime_r applies the timezone.
  const int64_t now = FocusService::now();
  day = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
}

bool TasksActivity::dayRolledOver() {
  const tasks::DayContext drawn = day;
  refreshClock();
  if (!tasks::dayChanged(drawn, day)) return false;
  rebuildRows();  // local midnight passed: Today changed
  requestUpdate();
  return true;
}

// Rebuilds every row from the Task list and the clock. Habit rows go after the Task rows (Today view
// only), under their own heading; the Stats entry goes after the "All open Tasks" row.
void TasksActivity::rebuildRows() {
  refreshClock();
  refreshHabitInfo();  // reads the Tick files, so before the lock
  {
    RenderLock lock(*this);
    rebuildRowsLocked();
  }
  finishEdit();
}

// The caller holds the render lock: the items point into the Task list, so a mutation and the rebuild
// must happen under one lock or the render task could draw from freed titles.
void TasksActivity::rebuildRowsLocked() {
  refreshClock();
  rowsOutOfMemory = false;
  closeRouting();  // the old table maps row positions that no longer mean the same rows; the next render reopens it
  const auto& all = list.tasks();
  const auto& habitRows = habitList.habits();

  rows.clear();
  subtitles.clear();
  items.clear();
  const size_t capacity = all.size() + habitRows.size() + 8;
  // Heading text for the first row of each section; null elsewhere. Sized for every row up front.
  std::vector<const char*, records::PsramAllocator<const char*>> headings;
  if (!reserveChecked(rows, capacity) || !reserveChecked(subtitles, capacity) || !reserveChecked(items, capacity) ||
      !reserveChecked(headings, capacity)) {
    LOG_ERR("TASKS", "Out of memory for %u rows", static_cast<unsigned>(capacity));
    rowsOutOfMemory = true;
    return;
  }
  rows.push_back({RowKind::Add, -1});

  headings.push_back(nullptr);
  auto addTaskRow = [&](size_t index, const char* heading) {
    rows.push_back({RowKind::Task, static_cast<int16_t>(index)});
    headings.push_back(heading);
  };

  if (view == View::Today) {
    const auto today = tasks::todayRows(all, day);
    bool haveGroup = false;
    Group last = Group::Overdue;
    for (const auto& row : today) {
      const bool first = !haveGroup || row.group != last;
      addTaskRow(row.index, first ? groupHeading(row.group) : nullptr);
      haveGroup = true;
      last = row.group;
    }
    const auto done = tasks::recentDoneRows(all, day, 0);
    if (today.empty() && done.empty()) {
      rows.push_back({RowKind::Empty, -1});
      headings.push_back(nullptr);
    }
    bool firstDone = true;
    for (size_t index : done) {
      addTaskRow(index, firstDone ? tr(STR_TASKS_DONE) : nullptr);
      firstDone = false;
    }
    // Habits come after the Tasks (#61).
    for (size_t i = 0; i < habitRows.size() && i < habits::kMaxHabits; ++i) {
      rows.push_back({RowKind::Habit, static_cast<int16_t>(i)});
      headings.push_back(i == 0 ? tr(STR_HABITS_TITLE) : nullptr);
    }
    rows.push_back({RowKind::OpenAll, -1});
    headings.push_back(nullptr);
    rows.push_back({RowKind::Stats, -1});
    headings.push_back(nullptr);
  } else {
    for (size_t index : tasks::allOpenRows(all)) addTaskRow(index, nullptr);
    bool firstDone = true;
    for (size_t index : tasks::recentDoneRows(all, day, tasks::kDoneVisibleDays)) {
      addTaskRow(index, firstDone ? tr(STR_TASKS_DONE) : nullptr);
      firstDone = false;
    }
    rows.push_back({RowKind::BackToToday, -1});
    headings.push_back(nullptr);
  }

  // Subtitles first, so `subtitles` never reallocates once the items point into it.
  subtitles.assign(rows.size(), records::PsramString());
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].kind == RowKind::Habit) {
      const HabitInfo& info = habitInfo[rows[i].task];
      if (info.streak > 0) {
        char streakText[32];
        snprintf(streakText, sizeof(streakText), tr(STR_HABITS_STREAK_ROW), static_cast<unsigned>(info.streak));
        records::assignChecked(subtitles[i], streakText);
      }
      continue;
    }
    if (rows[i].kind != RowKind::Task) continue;
    const tasks::Task& t = all[rows[i].task];
    std::string s;
    if (t.hasDue) s = tasks::formatDay(t.due);
    if (t.pinned && !t.done) s += s.empty() ? tr(STR_TASKS_PINNED) : std::string(", ") + tr(STR_TASKS_PINNED);
    records::assignChecked(subtitles[i], s);  // on failure the row simply has no subtitle
  }
  snprintf(openAllValue, sizeof(openAllValue), "%u", static_cast<unsigned>(list.openCount()));

  items.assign(rows.size(), fui::ListItem{});
  for (size_t i = 0; i < rows.size(); ++i) {
    fui::ListItem& item = items[i];
    item.actionValue = static_cast<int16_t>(i);
    item.sectionHeading = headings[i];
    switch (rows[i].kind) {
      case RowKind::Add:
        item.label = tr(STR_TASKS_ADD);
        break;
      case RowKind::Task: {
        const tasks::Task& t = all[rows[i].task];
        item.label = t.title.c_str();
        if (!subtitles[i].empty()) item.subtitle = subtitles[i].c_str();
        item.toggle = true;
        item.toggleChecked = t.done;
        break;
      }
      case RowKind::Habit: {
        const habits::Habit& h = habitRows[rows[i].task];
        item.label = h.title.c_str();
        if (!subtitles[i].empty()) item.subtitle = subtitles[i].c_str();
        item.toggle = true;
        item.toggleChecked = habitInfo[rows[i].task].ticked;
        break;
      }
      case RowKind::Empty:
        item.label = tr(STR_TASKS_NOTHING_TODAY);
        item.enabled = false;
        break;
      case RowKind::OpenAll:
        item.label = tr(STR_TASKS_ALL_OPEN);
        item.value = openAllValue;
        break;
      case RowKind::BackToToday:
        item.label = tr(STR_TASKS_TODAY);
        break;
      case RowKind::Stats:
        item.label = tr(STR_STATS_TITLE);
        break;
    }
  }
  if (nav.selected >= static_cast<int>(rows.size())) nav.selected = static_cast<int>(rows.size()) - 1;
  if (nav.selected < 0) nav.selected = 0;
}

void TasksActivity::dropRowsLocked() {
  rows.clear();
  subtitles.clear();
  items.clear();
}

// After the rebuild under the lock: the one-time out-of-memory message.
void TasksActivity::finishEdit() {
  if (rowsOutOfMemory && !outOfMemoryShown) {
    outOfMemoryShown = true;
    showMessage(StrId::STR_TASKS_NO_MEMORY);
  }
}

void TasksActivity::switchView(View next) {
  view = next;
  nav.reset();
  rebuildRows();
  requestUpdate();
}

// Today's Tick and the streak of every Habit. Reads only the cached month files: today's month, and the
// previous one when a streak reaches back past the 1st. The newest Tick Day (for the clock check) is read
// once per Day.
void TasksActivity::refreshHabitInfo() {
  std::fill(std::begin(habitInfo), std::end(habitInfo), HabitInfo{});
  if (!habitsLoaded || !day.valid) return;
  tickBook.resetFailure();
  if (newestTickFor != day.today) {
    newestTick = tickBook.newestDay(day.today);
    if (newestTick != habits::kNewestUnknown) newestTickFor = day.today;  // an unread month is asked again
  }
  const auto& all = habitList.habits();
  for (size_t i = 0; i < all.size() && i < habits::kMaxHabits; ++i) {
    const std::string_view id(all[i].id.data(), all[i].id.size());
    const habits::TickedFn ticked = [&](int64_t d) { return tickBook.ticked(id, d); };
    habitInfo[i].ticked = ticked(day.today);
    habitInfo[i].streak = habits::currentStreak(ticked, day.today);
  }
  if (tickBook.readFailed()) LOG_ERR("TASKS", "Could not read this month's Ticks");
}

void TasksActivity::toggleHabit(int habitIndex) {
  if (habitIndex < 0 || habitIndex >= static_cast<int>(habitList.habits().size())) return;
  const habits::Habit& habit = habitList.habits()[habitIndex];
  const std::string id(habit.id.data(), habit.id.size());  // copied: the list is rebuilt below
  const bool on = !habitInfo[habitIndex].ticked;
  refreshClock();
  habits::TickResult result;
  {
    // The Tick files this touches are already cached by refreshHabitInfo(); the write is the only SD access.
    RenderLock lock(*this);
    result = habits::setTick(habitList, tickBook, id, day.today, on, /*automatic=*/false, day, newestTick,
                             esp_random() & 0x3FFFFFFFu);
    if (result == habits::TickResult::Ok && on && (newestTick == habits::kNoDay || day.today > newestTick)) {
      newestTick = day.today;
    }
    dropRowsLocked();  // the Habit list may have been rebuilt (best streak): the rows point into it
  }
  refreshHabitInfo();
  {
    RenderLock lock(*this);
    rebuildRowsLocked();
  }
  finishEdit();
  showHabitResult(result);
  requestUpdate();
}

void TasksActivity::openHabit(int habitIndex) {
  if (habitIndex < 0 || habitIndex >= static_cast<int>(habitList.habits().size())) return;
  const habits::Habit& habit = habitList.habits()[habitIndex];
  const std::string id(habit.id.data(), habit.id.size());
  auto detail = makeUniqueNoThrow<HabitDetailActivity>(renderer, mappedInput, id);
  if (!detail) {
    LOG_ERR("TASKS", "OOM: Habit calendar (%u bytes)", static_cast<unsigned>(sizeof(HabitDetailActivity)));
    showMessage(StrId::STR_TASKS_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(detail), [this](const ActivityResult&) { reloadHabits(); });
}

// After the calendar closes: it may have changed Ticks and the best streak, so read everything again.
void TasksActivity::reloadHabits() {
  {
    RenderLock lock(*this);
    dropRowsLocked();
  }
  habitsLoaded = habitList.load();  // SD reads happen outside the lock
  tickBook.clear();
  newestTickFor = INT64_MIN;
  refreshClock();
  refreshHabitInfo();
  {
    RenderLock lock(*this);
    rebuildRowsLocked();
  }
  finishEdit();
  requestUpdate();
}

void TasksActivity::showHabitResult(habits::TickResult result) {
  switch (result) {
    case habits::TickResult::Ok:
    case habits::TickResult::NotFound:
    case habits::TickResult::Future:
    case habits::TickResult::BeforeStart:
      return;
    case habits::TickResult::ClockUnset:
      reading::clockHint().noteSessionSkipped();  // Home asks for the clock too
      showMessage(StrId::STR_HABITS_ASK_DATE);
      return;
    case habits::TickResult::ClockBehind:
      showMessage(StrId::STR_HABITS_ASK_DATE);
      return;
    case habits::TickResult::ReadFailed:
    case habits::TickResult::SaveFailed:
      showMessage(StrId::STR_HABITS_SAVE_FAILED);
      return;
    case habits::TickResult::OutOfMemory:
      showMessage(StrId::STR_TASKS_NO_MEMORY);
      return;
  }
}

void TasksActivity::showMessage(StrId message) {
  const std::string ok = tr(STR_OK_BUTTON);
  const char* options[] = {ok.c_str()};
  optionPopup.showMessage("", I18N.get(message), options, 1, 0, [](int) {});
  requestUpdate();
}

void TasksActivity::showResult(TaskResult result) {
  switch (result) {
    case TaskResult::Ok:
    case TaskResult::BadTitle:
    case TaskResult::NotFound:
      return;
    case TaskResult::CapReached:
      showMessage(StrId::STR_TASKS_LIMIT);
      return;
    case TaskResult::NewerSchema:
      showMessage(StrId::STR_TASKS_NEWER);
      return;
    case TaskResult::TooLarge:
    case TaskResult::IoError:
      showMessage(StrId::STR_TASKS_SAVE_FAILED);
      return;
    case TaskResult::OutOfMemory:
      showMessage(StrId::STR_TASKS_NO_MEMORY);
      return;
  }
}

void TasksActivity::addTask(const std::string& title) {
  refreshClock();
  // Quick add takes a title only. On the Today screen the new Task is due today so it shows up
  // there; while the clock is unset (no "today") it is Pinned instead. From "All open Tasks" it
  // has no due date.
  const bool onToday = view == View::Today;
  const bool hasDue = onToday && day.valid;
  const bool pinned = onToday && !day.valid;
  TaskResult result;
  {
    RenderLock lock(*this);
    result = list.add(title, hasDue, day.today, pinned, day.now, esp_random() & 0x3FFFFFFFu);
    rebuildRowsLocked();
  }
  finishEdit();
  showResult(result);
  requestUpdate();
}

void TasksActivity::toggleDone(int taskIndex) {
  const tasks::Task& task = list.tasks()[taskIndex];
  const std::string id(task.id.data(), task.id.size());  // copied: the list is rebuilt below
  const bool done = !task.done;
  refreshClock();
  TaskResult result;
  {
    RenderLock lock(*this);
    result = list.setDone(id, done, day.now);
    rebuildRowsLocked();
  }
  finishEdit();
  showResult(result);
  requestUpdate();
}

void TasksActivity::showTaskMenu(int taskIndex) {
  const tasks::Task& task = list.tasks()[taskIndex];
  const std::string id(task.id.data(), task.id.size());
  const std::string title(task.title.data(), task.title.size());
  const bool pinned = task.pinned;
  const std::string pinLabel = pinned ? tr(STR_TASKS_UNPIN) : tr(STR_TASKS_PIN);
  const std::string deleteLabel = tr(STR_DELETE);
  const char* options[] = {pinLabel.c_str(), deleteLabel.c_str()};
  optionPopup.show(tr(STR_HOME_TASKS), title.c_str(), options, 2, 0, [this, id, pinned](int choice) {
    refreshClock();
    TaskResult result;
    {
      RenderLock lock(*this);
      result = choice == 0 ? list.setPinned(id, !pinned, day.now) : list.remove(id, day.now);
      rebuildRowsLocked();
    }
    finishEdit();
    showResult(result);
    requestUpdate();
  });
  requestUpdate();
}

void TasksActivity::activateIndex(int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  nav.selected = index;
  app.clearTapFlash();
  if (dayRolledOver()) return;  // the rows moved under the finger: redraw first, ignore this tap
  const Row row = rows[index];
  switch (row.kind) {
    case RowKind::Add:
      {
        auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_TASKS_NEW),
                                                                 std::string(), kMaxTitleChars, InputType::Text);
        if (!keyboard) {
          LOG_ERR("TASKS", "OOM: keyboard (%u bytes)", static_cast<unsigned>(sizeof(KeyboardEntryActivity)));
          showMessage(StrId::STR_TASKS_NO_MEMORY);
          return;
        }
        startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
          if (result.isCancelled) return;
          addTask(std::get<KeyboardResult>(result.data).text);
        });
      }
      return;
    case RowKind::Task:
      toggleDone(row.task);
      return;
    case RowKind::Habit:
      toggleHabit(row.task);
      return;
    case RowKind::Empty:
      return;
    case RowKind::OpenAll:
      switchView(View::AllOpen);
      return;
    case RowKind::BackToToday:
      switchView(View::Today);
      return;
    case RowKind::Stats:
      activityManager.goToStats();
      return;
  }
}

void TasksActivity::onRowLongPress(int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  const RowKind kind = rows[index].kind;
  if (kind != RowKind::Task && kind != RowKind::Habit) return;
  app.clearTapFlash();
  if (dayRolledOver()) return;
  if (kind == RowKind::Habit) {
    openHabit(rows[index].task);  // hold a Habit for its calendar; a tap ticks it
    return;
  }
  showTaskMenu(rows[index].task);
}

#if FREEINK_CAP_TOUCH
bool TasksActivity::canSwipeDelete(int index) const {
  return index >= 0 && index < static_cast<int>(rows.size()) &&
         (rows[index].kind == RowKind::Task || rows[index].kind == RowKind::Habit);
}

void TasksActivity::swipeDelete(int index) { onRowLongPress(index); }

// A Habit's swipe icon opens its calendar (the same as a long-press); a Task's deletes.
bool TasksActivity::swipeRevealOpens(int index) const {
  return index >= 0 && index < static_cast<int>(rows.size()) && rows[index].kind == RowKind::Habit;
}
#endif

bool TasksActivity::handleCustomInput() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  return false;
}

void TasksActivity::onBackButton() {
  if (view == View::AllOpen) {
    switchView(View::Today);
    return;
  }
  finish();
}

void TasksActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;  // physical buttons stay in loop()
  syncListViewport(screen, props);
#if FREEINK_CAP_TOUCH
  configureSwipeDelete(screen, props);
#endif
  screen.list(props);
}

void TasksActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
