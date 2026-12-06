#include "FocusIntentActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstddef>
#include <ctime>
#include <memory>
#include <string>

#include "MappedInputManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "focus/FocusLog.h"
#include "focus/FocusService.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"

namespace fui = freeink::ui;

namespace {
constexpr size_t kMaxIntentChars = 80;
}

FocusIntentActivity::FocusIntentActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("FocusIntent", renderer, mappedInput), list(records::SdRecordIo::instance()) {}

const char* FocusIntentActivity::headerTitle() const { return tr(STR_FOCUS_INTENT); }

void FocusIntentActivity::onEnter() {
  UiListActivity::onEnter();
  if (!list.load()) LOG_ERR("FOCI", "Could not read the Tasks file");  // the typed Intent still works
  rebuildRows();
  requestUpdate();
}

// Rows: Type an intent | No intent (only while one is set) | open Tasks, due today first.
void FocusIntentActivity::rebuildRows() {
  RenderLock lock(*this);
  rows.clear();
  items.clear();
  // At most two fixed rows and kMaxTasksShown Tasks: reserved once so the rebuild never grows the internal heap.
  rows.reserve(kMaxTasksShown + 2);
  items.reserve(kMaxTasksShown + 2);
  rows.push_back({RowKind::Type, -1});
  if (!FOCUS.shownIntent().empty()) rows.push_back({RowKind::None, -1});

  const auto& all = list.tasks();
  const int64_t now = FocusService::now();
  const tasks::DayContext day = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
  size_t shown = 0;
  const size_t firstTaskRow = rows.size();
  for (const auto& row : tasks::todayRows(all, day)) {
    if (shown >= kMaxTasksShown) break;
    rows.push_back({RowKind::Task, static_cast<int16_t>(row.index)});
    ++shown;
  }
  for (size_t index : tasks::allOpenRows(all)) {
    if (shown >= kMaxTasksShown) break;
    // Already listed as due today? (at most kMaxTasksShown rows to look through)
    const bool listed = std::any_of(rows.begin() + static_cast<std::ptrdiff_t>(firstTaskRow), rows.end(),
                                    [index](const Row& r) { return r.task == static_cast<int16_t>(index); });
    if (listed) continue;
    rows.push_back({RowKind::Task, static_cast<int16_t>(index)});
    ++shown;
  }

  items.assign(rows.size(), fui::ListItem{});
  bool firstTask = true;
  for (size_t i = 0; i < rows.size(); ++i) {
    fui::ListItem& item = items[i];
    item.actionValue = static_cast<int16_t>(i);
    switch (rows[i].kind) {
      case RowKind::Type:
        item.label = tr(STR_FOCUS_INTENT_TYPE);
        break;
      case RowKind::None:
        item.label = tr(STR_FOCUS_INTENT_NONE);
        break;
      case RowKind::Task:
        item.label = all[rows[i].task].title.c_str();
        if (firstTask) item.sectionHeading = tr(STR_FOCUS_INTENT_TASKS);
        firstTask = false;
        break;
    }
  }
  if (nav.selected >= static_cast<int>(rows.size())) nav.selected = static_cast<int>(rows.size()) - 1;
  if (nav.selected < 0) nav.selected = 0;
}

void FocusIntentActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  nav.selected = index;
  app.clearTapFlash();
  const Row row = rows[index];
  switch (row.kind) {
    case RowKind::Type: {
      auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_FOCUS_INTENT_TITLE),
                                                               FOCUS.shownIntent(), kMaxIntentChars, InputType::Text);
      if (!keyboard) {
        LOG_ERR("FOCI", "OOM: keyboard");
        return;
      }
      startActivityForResult(std::move(keyboard), [](const ActivityResult& result) {
        if (result.isCancelled) return;
        FOCUS.setIntent(std::get<KeyboardResult>(result.data).text, "");
        finish();
      });
      return;
    }
    case RowKind::None:
      FOCUS.clearIntent();
      finish();
      return;
    case RowKind::Task: {
      const tasks::Task& task = list.tasks()[row.task];
      FOCUS.setIntent(std::string(task.title.data(), task.title.size()), std::string(task.id.data(), task.id.size()));
      finish();
      return;
    }
  }
}

void FocusIntentActivity::buildScreen(UiScreen& screen) {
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
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  screen.list(props);
}
