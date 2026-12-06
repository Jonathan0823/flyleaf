#include "TasksActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <esp_random.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "records/SdRecordIo.h"

namespace fui = freeink::ui;
using tasks::Group;
using TaskResult = tasks::TaskList::Result;

namespace {
constexpr size_t kMaxTitleChars = 120;
constexpr unsigned long kClockCheckMs = 30000;  // notice local midnight while the screen is open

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
}  // namespace

TasksActivity::TasksActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Tasks", renderer, mappedInput, /*wantsTouchLongPress=*/true),
      list(records::SdRecordIo::instance()) {}

void TasksActivity::onEnter() {
  UiListActivity::onEnter();
  view = View::Today;
  const bool ok = list.load();
  rebuildRows();
  if (!ok) {
    LOG_ERR("TASKS", "Could not read the Tasks file");
    showMessage(StrId::STR_TASKS_LOAD_FAILED);
  }
  requestUpdate();
}

const char* TasksActivity::headerTitle() const {
  return view == View::Today ? tr(STR_HOME_TASKS) : tr(STR_TASKS_ALL_OPEN);
}

void TasksActivity::refreshClock() {
  // FocusService::now() is the trusted clock (0 until it is set); localtime_r applies the timezone.
  const int64_t now = FocusService::now();
  int32_t offset = 0;
  if (now > 0) {
    const time_t epoch = static_cast<time_t>(now);
    struct tm local{};
    if (localtime_r(&epoch, &local) != nullptr) offset = static_cast<int32_t>(local.tm_gmtoff);
  }
  day = tasks::makeDayContext(now, offset);
}

// Rebuilds every row from the Task list and the clock. Habit rows (#61) go right after the Add row,
// under their own heading; the Stats entry (#59) goes after the "All open Tasks" row.
void TasksActivity::rebuildRows() {
  RenderLock lock(*this);
  refreshClock();
  const auto& all = list.tasks();

  rows.clear();
  rows.reserve(all.size() + 8);
  rows.push_back({RowKind::Add, -1});

  // Heading text for the first row of each section; null elsewhere.
  std::vector<const char*> headings;
  headings.reserve(all.size() + 8);
  headings.push_back(nullptr);
  auto addTaskRow = [&](size_t index, const char* heading) {
    rows.push_back({RowKind::Task, static_cast<int16_t>(index)});
    headings.push_back(heading);
  };

  if (view == View::Today) {
    // HABITS SECTION (#61): add the Habit rows here.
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
    rows.push_back({RowKind::OpenAll, -1});
    headings.push_back(nullptr);
    // STATS ENTRY (#59): add the Stats row here.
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
  subtitles.assign(rows.size(), std::string());
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].kind != RowKind::Task) continue;
    const tasks::Task& t = all[rows[i].task];
    std::string& s = subtitles[i];
    if (t.hasDue) s = tasks::formatDay(t.due);
    if (t.pinned && !t.done) s += s.empty() ? tr(STR_TASKS_PINNED) : std::string(", ") + tr(STR_TASKS_PINNED);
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
    }
  }
  if (nav.selected >= static_cast<int>(rows.size())) nav.selected = static_cast<int>(rows.size()) - 1;
  if (nav.selected < 0) nav.selected = 0;
}

void TasksActivity::switchView(View next) {
  view = next;
  nav.reset();
  rebuildRows();
  requestUpdate();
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
  }
  rebuildRows();
  showResult(result);
  requestUpdate();
}

void TasksActivity::toggleDone(const tasks::Task& task) {
  const std::string id = task.id;
  const bool done = !task.done;
  refreshClock();
  TaskResult result;
  {
    RenderLock lock(*this);
    result = list.setDone(id, done, day.now);
  }
  rebuildRows();
  showResult(result);
  requestUpdate();
}

void TasksActivity::showTaskMenu(const tasks::Task& task) {
  const std::string id = task.id;
  const bool pinned = task.pinned;
  const std::string pinLabel = pinned ? tr(STR_TASKS_UNPIN) : tr(STR_TASKS_PIN);
  const std::string deleteLabel = tr(STR_DELETE);
  const char* options[] = {pinLabel.c_str(), deleteLabel.c_str()};
  optionPopup.show(tr(STR_HOME_TASKS), task.title.c_str(), options, 2, 0, [this, id, pinned](int choice) {
    refreshClock();
    TaskResult result;
    {
      RenderLock lock(*this);
      result = choice == 0 ? list.setPinned(id, !pinned, day.now) : list.remove(id, day.now);
    }
    rebuildRows();
    showResult(result);
    requestUpdate();
  });
  requestUpdate();
}

void TasksActivity::activateIndex(int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  nav.selected = index;
  app.clearTapFlash();
  const Row row = rows[index];
  switch (row.kind) {
    case RowKind::Add:
      startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_TASKS_NEW),
                                                                     std::string(), kMaxTitleChars, InputType::Text),
                             [this](const ActivityResult& result) {
                               if (result.isCancelled) return;
                               addTask(std::get<KeyboardResult>(result.data).text);
                             });
      return;
    case RowKind::Task: {
      // Copy first: toggleDone rebuilds the list the reference points into.
      const tasks::Task task = list.tasks()[row.task];
      toggleDone(task);
      return;
    }
    case RowKind::Empty:
      return;
    case RowKind::OpenAll:
      switchView(View::AllOpen);
      return;
    case RowKind::BackToToday:
      switchView(View::Today);
      return;
  }
}

void TasksActivity::onRowLongPress(int index) {
  if (index < 0 || index >= static_cast<int>(rows.size()) || rows[index].kind != RowKind::Task) return;
  app.clearTapFlash();
  const tasks::Task task = list.tasks()[rows[index].task];
  showTaskMenu(task);
}

bool TasksActivity::handleCustomInput() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  const unsigned long ms = millis();
  if (ms - lastClockCheckMs >= kClockCheckMs) {
    lastClockCheckMs = ms;
    const int64_t before = day.valid ? day.today : -1;
    refreshClock();
    if ((day.valid ? day.today : -1) != before) {
      rebuildRows();  // local midnight passed: Today changed
      requestUpdate();
    }
  }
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
  screen.list(props);
}

void TasksActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
