#include "TasksActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <string_view>

#include "CrossPointSettings.h"
#include "HabitDetailActivity.h"
#include "MappedInputManager.h"
#include "WeekdayPickerActivity.h"
#include "activities/ActivityManager.h"
#include "activities/util/IntervalSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/FlyleafStyle.h"
#include "components/MonthNavRow.h"
#include "components/UITheme.h"
#include "devicemode/DeviceModeUi.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "habits/HabitDraft.h"
#include "habits/HabitStreak.h"
#include "reading/ClockHint.h"
#include "reading/ReadingLog.h"
#include "records/SdRecordIo.h"
#include "util/LocalUtcOffset.h"
#include "util/TaskDueText.h"

namespace fui = freeink::ui;
using TaskResult = tasks::TaskList::Result;

namespace {
constexpr std::string_view kRepeatMarker = "~ ";
constexpr size_t kMaxTitleChars = 120;
// Right-hand zone of a Habit row: holds the small chevron that opens the calendar. The tap target is wider than the
// drawn zone (it reaches over the streak), so it stays easy to hit.
constexpr int kChevronZone = 30;
constexpr int kChevronTapZone = 44;
// Habit row: the 7-Day dots then the streak, left of the chevron. A dot is a small circle; today's gets a ring.
constexpr int kWeekDot = 10;
constexpr int kWeekDotGap = 10;
constexpr int kWeekStripWidth = habits::kWeekDays * kWeekDot + (habits::kWeekDays - 1) * kWeekDotGap;
constexpr int kStreakSlot = 62;  // fits the "Streak" column label above it
constexpr int kTodayRing = 3;
// Folded line: one smaller dot per Habit at the right edge.
constexpr int kFoldDot = 10;
constexpr int kFoldDotGap = 4;
constexpr int kFoldMargin = 16;

int foldStripWidth(const size_t count) {
  return count == 0 ? 0 : static_cast<int>(count) * kFoldDot + (static_cast<int>(count) - 1) * kFoldDotGap;
}

// The Habit row's tick box, at the row's left (22 px, as the Task rows' box: 2 px frame, the fill inset when
// ticked). BW1: a set bit is ink, drawn in the row's foreground so a selected row inverts it.
constexpr int kTickBoxSize = 22;
const uint8_t kTickBoxOff[] = {
    0x7F, 0xFF, 0xF8, 0xFF, 0xFF, 0xFC, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00,
    0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0,
    0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C,
    0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xFF, 0xFF, 0xFC, 0x7F, 0xFF, 0xF8,
};
const uint8_t kTickBoxOn[] = {
    0x7F, 0xFF, 0xF8, 0xFF, 0xFF, 0xFC, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC3, 0xFF,
    0x0C, 0xC7, 0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC7,
    0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC7, 0xFF, 0x8C, 0xC3, 0xFF, 0x0C,
    0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xC0, 0x00, 0x0C, 0xFF, 0xFF, 0xFC, 0x7F, 0xFF, 0xF8,
};
fui::BitmapRef tickBox(const bool ticked) {
  return fui::BitmapRef{ticked ? kTickBoxOn : kTickBoxOff, kTickBoxSize, kTickBoxSize, fui::BitmapFormat::BW1, false};
}

// A dot: filled when ticked, an outline otherwise. `ink` is false on a selected (inverted) row.
void drawDot(const GfxRenderer& renderer, const int x, const int y, const int size, const bool filled, const bool ink) {
  if (filled) {
    renderer.fillRoundedRect(x, y, size, size, size / 2, ink ? Color::Black : Color::White);
  } else {
    renderer.drawRoundedRect(x, y, size, size, 1, size / 2, ink);
  }
}

// The two-stroke chevron used at the right end of the Today rows: right-pointing (Habit rows, a folded heading) or
// down-pointing (an open heading).
void drawChevron(const GfxRenderer& renderer, const int cx, const int cy, const bool down, const bool ink) {
  for (int d = 0; d < 2; ++d) {
    if (down) {
      renderer.drawLine(cx - 6 + d, cy - 3, cx + d, cy + 3, ink);
      renderer.drawLine(cx + d, cy + 3, cx + 6 + d, cy - 3, ink);
    } else {
      renderer.drawLine(cx - 3 + d, cy - 6, cx + 3 + d, cy, ink);
      renderer.drawLine(cx + 3 + d, cy, cx - 3 + d, cy + 6, ink);
    }
  }
}
// Planner (handheld only): the theme header, then the date block and the stat strip.
constexpr int kDateBlockHeight = flyleafstyle::kDateBlockHeight;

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
  // On touch boards no row is selected until Up or Down is pressed, as on Home: a tap needs no selection.
  selectionShown = !mappedInput.hasTouch();
  view = View::Today;
  const bool ok = list.load();
  // Habits are reread on every entry: the web page may have changed them while Connect was open.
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
  return view == View::Today ? tr(STR_TASKS_TODAY) : tr(STR_TASKS_ALL_OPEN);
}

bool TasksActivity::plannerShown() const { return view == View::Today && !devicemodeui::isLandscape(renderer); }

void TasksActivity::drawChrome() {
  if (!plannerShown()) {
    UiListActivity::drawChrome();
    return;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, headerTitle());
  drawPlanner(metrics.topPadding + metrics.headerHeight);
}

// The date block and the stat strip, black on white. Numbers are plain bold; the strip is split by 1 px rules.
void TasksActivity::drawPlanner(const int top) const {
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int left = safe.x + UITheme::getInstance().getMetrics().contentSidePadding;
  const int right = safe.x + safe.width - UITheme::getInstance().getMetrics().contentSidePadding;

  // Date block: the day number, then the weekday and "Month Year" beside it.
  if (day.valid) {
    int year = 0;
    int month = 1;
    int dayOfMonth = 1;
    tasks::civilOfDay(day.today, year, month, dayOfMonth);
    char number[8];
    snprintf(number, sizeof(number), "%d", dayOfMonth);
    const int numberWidth = renderer.getTextWidth(CLOCK_42_FONT_ID, number);
    const int numberHeight = renderer.getLineHeight(CLOCK_42_FONT_ID);
    renderer.drawText(CLOCK_42_FONT_ID, left, top + (kDateBlockHeight - numberHeight) / 2, number);

    char monthName[32];
    monthnav::listItem(tr(STR_HABITS_MONTHS), month - 1, monthName, sizeof(monthName));
    char monthYear[48];
    snprintf(monthYear, sizeof(monthYear), "%s %d", monthName, year);
    const int textX = left + numberWidth + 16;
    const int weekdayHeight = renderer.getLineHeight(UI_12_FONT_ID);
    const int monthHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const int textTop = top + (kDateBlockHeight - weekdayHeight - monthHeight) / 2;
    const int textWidth = right - textX;
    const std::string weekday = renderer.truncatedText(
        UI_12_FONT_ID, WeekdayPickerActivity::dayName(tasks::weekdayOfDay(day.today)), textWidth, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, textX, textTop, weekday.c_str(), true, EpdFontFamily::BOLD);
    const std::string monthText = renderer.truncatedText(UI_10_FONT_ID, monthYear, textWidth, EpdFontFamily::REGULAR);
    renderer.drawText(UI_10_FONT_ID, textX, textTop + weekdayHeight, monthText.c_str());
  } else {
    const int h = renderer.getLineHeight(UI_10_FONT_ID);
    renderer.drawText(UI_10_FONT_ID, left, top + (kDateBlockHeight - h) / 2, tr(STR_TASKS_SET_CLOCK_FIRST));
  }

  // Stat strip: Tasks, Overdue, Habits.
  const size_t habitTotal = std::min<size_t>(habitList.habits().size(), habits::kMaxHabits);
  unsigned habitTicked = 0;
  for (size_t i = 0; i < habitTotal; ++i) habitTicked += habitInfo[i].ticked ? 1 : 0;

  char values[flyleafstyle::kStatColumns][16];
  char captions[flyleafstyle::kStatColumns][40];
  snprintf(values[0], sizeof(values[0]), "%u/%u", static_cast<unsigned>(counts.done),
           static_cast<unsigned>(counts.total));
  snprintf(captions[0], sizeof(captions[0]), "%s", tr(STR_TASKS_PLANNER_DONE));
  snprintf(values[1], sizeof(values[1]), "%u", static_cast<unsigned>(counts.overdue));
  if (counts.overdue == 0) {
    snprintf(captions[1], sizeof(captions[1]), "%s", tr(STR_TASKS_PLANNER_NONE));
  } else if (counts.oldestOverdueDays == 1) {
    snprintf(captions[1], sizeof(captions[1]), "%s", tr(STR_TASKS_PLANNER_OLDEST_ONE));
  } else {
    snprintf(captions[1], sizeof(captions[1]), tr(STR_TASKS_PLANNER_OLDEST),
             static_cast<unsigned>(counts.oldestOverdueDays));
  }
  snprintf(values[2], sizeof(values[2]), "%u/%u", habitTicked, static_cast<unsigned>(habitTotal));
  snprintf(captions[2], sizeof(captions[2]), tr(STR_TASKS_PLANNER_MIN_READ), static_cast<unsigned>(readMinutesToday));
  const flyleafstyle::StatCell cells[flyleafstyle::kStatColumns] = {{tr(STR_HOME_TASKS), values[0], captions[0]},
                                                                    {tr(STR_TASKS_OVERDUE), values[1], captions[1]},
                                                                    {tr(STR_HABITS_TITLE), values[2], captions[2]}};
  flyleafstyle::statStrip(renderer, left, top + kDateBlockHeight, right - left,
                          flyleafstyle::statStripHeight(renderer, UI_12_FONT_ID), cells, UI_12_FONT_ID);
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

// Rebuilds every row from the Task list and the clock. Today view: Habits, Overdue, Today (+ Add a task), Done today,
// All open Tasks, Reading stats.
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
  // Midnight passed since the Habit info and reading minutes were read: finishEdit() reads them again.
  infoStale = tasks::dayChanged(infoFor, day);
  rowsOutOfMemory = false;
  closeRouting();  // the old table maps row positions that no longer mean the same rows; the next render reopens it
  const auto& all = list.tasks();
  const auto& habitRows = habitList.habits();
  rows.clear();
  subtitles.clear();
  labels.clear();
  items.clear();
  // The Task sections and the stat strip belong to the Today view only.
  tasks::LedgerSections ledger;
  counts = tasks::PlannerCounts{};
  if (view == View::Today) {
    if (!tasks::ledgerSections(all, day, ledger)) {
      LOG_ERR("TASKS", "Out of memory for the Today sections (%u Tasks)", static_cast<unsigned>(all.size()));
      rowsOutOfMemory = true;
      return;
    }
    counts = tasks::plannerCounts(all, day, ledger);
  }
  const size_t capacity = all.size() + habitRows.size() + 8;
  // Heading text for the first row of each section; null elsewhere. Sized for every row up front.
  std::vector<const char*, records::PsramAllocator<const char*>> headings;
  if (!reserveChecked(rows, capacity) || !reserveChecked(subtitles, capacity) || !reserveChecked(labels, capacity) ||
      !reserveChecked(items, capacity) || !reserveChecked(headings, capacity)) {
    LOG_ERR("TASKS", "Out of memory for %u rows", static_cast<unsigned>(capacity));
    rowsOutOfMemory = true;
    return;
  }
  auto addPlainRow = [&](RowKind kind, int16_t index, const char* heading = nullptr) {
    rows.push_back({kind, index});
    headings.push_back(heading);
  };
  auto addTaskRow = [&](size_t index, const char* heading) {
    rows.push_back({RowKind::Task, static_cast<int16_t>(index)});
    headings.push_back(heading);
  };

  // The fold state is the saved setting: read here on every rebuild, so Today always opens as it was left.
  const bool habitsFolded = SETTINGS.habitsFolded != 0;
  foldDots = 0;
  if (view == View::Today) {
    // Habits first: the heading row folds the section; open, a row per Habit then "Add a habit"; folded, one line.
    addPlainRow(RowKind::HabitsHeader, -1);
    if (habitsFolded && !habitRows.empty()) {
      addPlainRow(RowKind::HabitsFolded, -1);
      foldDots = std::min<size_t>(habitRows.size(), habits::kMaxHabits);
    } else {  // open, or folded with no Habits yet: the first one must still be addable
      for (size_t i = 0; i < habitRows.size() && i < habits::kMaxHabits; ++i) {
        addPlainRow(RowKind::Habit, static_cast<int16_t>(i));
      }
      if (habitRows.size() < habits::kMaxHabits) addPlainRow(RowKind::AddHabit, -1);
    }
  }
  if (view == View::Today) {
    // Ledger sections: Overdue, Today (Pinned included, ending in "Add a task"), Done today. Each heading
    // carries its count, right-aligned; Overdue and Done today appear only when they have rows.
    snprintf(sectionTitles[kOverdueSection], sizeof(sectionTitles[kOverdueSection]), "%s", tr(STR_TASKS_OVERDUE));
    snprintf(sectionTitles[kTodaySection], sizeof(sectionTitles[kTodaySection]), "%s", tr(STR_TASKS_TODAY));
    snprintf(sectionTitles[kDoneSection], sizeof(sectionTitles[kDoneSection]), "%s", tr(STR_TASKS_DONE_TODAY));
    snprintf(sectionCounts[kOverdueSection], sizeof(sectionCounts[kOverdueSection]), "%u",
             static_cast<unsigned>(ledger.overdue.size()));
    snprintf(sectionCounts[kTodaySection], sizeof(sectionCounts[kTodaySection]), "%u",
             static_cast<unsigned>(ledger.today.size()));
    snprintf(sectionCounts[kDoneSection], sizeof(sectionCounts[kDoneSection]), "%u",
             static_cast<unsigned>(ledger.done.size()));
    bool first = true;
    for (size_t index : ledger.overdue) {
      addTaskRow(index, first ? sectionTitles[kOverdueSection] : nullptr);
      first = false;
    }
    first = true;
    for (size_t index : ledger.today) {
      addTaskRow(index, first ? sectionTitles[kTodaySection] : nullptr);
      first = false;
    }
    addPlainRow(RowKind::Add, -1,
                first ? sectionTitles[kTodaySection] : nullptr);  // an empty Today still gets its heading
    first = true;
    for (size_t index : ledger.done) {
      addTaskRow(index, first ? sectionTitles[kDoneSection] : nullptr);
      first = false;
    }
    rows.push_back({RowKind::OpenAll, -1});
    headings.push_back(nullptr);
    rows.push_back({RowKind::Stats, -1});
    headings.push_back(nullptr);
  } else {
    addPlainRow(RowKind::Add, -1);
    for (size_t index : tasks::allOpenRows(all, day)) addTaskRow(index, nullptr);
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
  labels.assign(rows.size(), records::PsramString());  // only recurring Tasks get one; the others show their title
  tasks::DetailLabels detailLabels;
  detailLabels[tasks::kLateOne] = tr(STR_TASKS_LATE_ONE);
  detailLabels[tasks::kLate] = tr(STR_TASKS_LATE);
  detailLabels[tasks::kRepeatsDaily] = tr(STR_TASKS_REPEATS_DAILY);
  detailLabels[tasks::kRepeatsEvery] = tr(STR_TASKS_REPEATS_EVERY);
  detailLabels[tasks::kRepeatsWeekly] = tr(STR_TASKS_REPEATS_WEEKLY);
  detailLabels[tasks::kRepeatsMonthly] = tr(STR_TASKS_REPEATS_MONTHLY);
  detailLabels[tasks::kPinnedDetail] = tr(STR_TASKS_PINNED_DETAIL);
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].kind == RowKind::HabitsFolded) {
      // The names still left today (cut with an ellipsis on screen); the dots are drawn over the right end of the row.
      // Bounded, in the activity's own workspace (not the stack): the row is cut on screen anyway.
      FoldedSummary& w = foldedSummary;
      for (size_t h = 0; h < foldDots; ++h) {
        w.titles[h] = std::string_view(habitRows[h].title.data(), habitRows[h].title.size());
        w.tickedToday[h] = habitInfo[h].ticked;
      }
      habits::leftToday(std::span<const std::string_view>(w.titles.data(), foldDots),
                        std::span<const bool>(w.tickedToday.data(), foldDots), w.left);
      if (w.left[0] == '\0') {
        snprintf(w.text, sizeof(w.text), "%s", tr(STR_HABITS_ALL_DONE));
      } else {
        snprintf(w.text, sizeof(w.text), tr(STR_HABITS_LEFT), w.left);
      }
      records::assignChecked(labels[i], w.text);  // on failure the row shows no names
      continue;
    }
    if (rows[i].kind != RowKind::Task) continue;
    const tasks::Task& t = all[rows[i].task];
    const std::string s = tasks::taskDetail(t, day, t.hasDue ? taskDueText(t.due, day) : std::string(), detailLabels);
    records::assignChecked(subtitles[i], s);  // on failure the row simply has no subtitle
  }
  snprintf(openAllValue, sizeof(openAllValue), "%u", static_cast<unsigned>(list.openCount()));

  items.assign(rows.size(), fui::ListItem{});
  for (size_t i = 0; i < rows.size(); ++i) {
    fui::ListItem& item = items[i];
    item.actionValue = static_cast<int16_t>(i);
    item.sectionHeading = headings[i];
    if (view == View::Today && headings[i]) {
      for (size_t s = 0; s < kSectionCount; ++s) {
        if (headings[i] == sectionTitles[s]) item.sectionValue = sectionCounts[s];
      }
    }
    switch (rows[i].kind) {
      case RowKind::Add:
        item.label = tr(STR_TASKS_ADD);
        break;
      case RowKind::Task: {
        const tasks::Task& t = all[rows[i].task];
        item.label = t.title.c_str();
        if (t.rep.active()) {
          // The UI font has no U+21BB, so the marker is plain ASCII. On out-of-memory the title shows as it is.
          const size_t size = kRepeatMarker.size() + t.title.size();
          // reserve() from an empty string allocates max(size, 30) + 1 bytes (libstdc++ doubles the SSO capacity).
          if (records::psram::canAllocate((size > 30 ? size : 30) + 1)) {
            records::PsramString& label = labels[i];
            label.reserve(size);
            label.append(kRepeatMarker.data(), kRepeatMarker.size()).append(t.title.data(), t.title.size());
            item.label = label.c_str();
          }
        }
        if (!subtitles[i].empty()) item.subtitle = subtitles[i].c_str();
        // An overdue Task's detail line ("3 days late") is bold.
        item.subtitleBold = view == View::Today && std::find(ledger.overdue.begin(), ledger.overdue.end(),
                                                             rows[i].task) != ledger.overdue.end();
        // The tick box leads the row, as on a Habit row; with no value slot the title also escapes the Habit rows'
        // valueInset. A recurring Task ticked today shows as done.
        const bool done = t.done || tasks::tickedToday(t, day);
        item.icon = tickBox(done);
        item.strikethrough = done;
        break;
      }
      case RowKind::HabitsHeader:
        item.label = tr(STR_HABITS_TITLE);
        item.bold = true;  // the chevron at its right end shows open or folded (drawOverlay)
        break;
      case RowKind::HabitsFolded:
        item.label = labels[i].empty() ? tr(STR_HABITS_TITLE) : labels[i].c_str();
        item.value = " ";  // reserves the room for the dots (props.valueInset)
        break;
      case RowKind::Habit: {
        const habits::Habit& h = habitRows[rows[i].task];
        item.label = h.title.c_str();
        // Today's tick box leads the row: a tap on the row ticks the Habit.
        item.icon = tickBox(habitInfo[rows[i].task].ticked);
        item.value = " ";  // reserves the room for the dots and the streak (props.valueInset)
        break;
      }
      case RowKind::AddHabit:
        item.label = tr(STR_HABITS_ADD);
        break;
      case RowKind::Empty:
        item.label = tr(STR_TASKS_NOTHING_TODAY);
        item.enabled = false;
        break;
      case RowKind::OpenAll:
        item.label = tr(STR_TASKS_ALL_OPEN);
        if (!habitRows.empty() && view == View::Today) {
          // The Habit rows reserve the value slot's room for their dots, so the count joins the label.
          char text[64];
          snprintf(text, sizeof(text), "%s (%s)", tr(STR_TASKS_ALL_OPEN), openAllValue);
          if (records::assignChecked(labels[i], text)) item.label = labels[i].c_str();
        } else {
          item.value = openAllValue;
        }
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
  labels.clear();
  items.clear();
}

// After the rebuild under the lock: the one-time out-of-memory message.
void TasksActivity::finishEdit() {
  if (infoStale) {
    // The rows moved to a new Day after the Habit info was read: read it for that Day and rebuild (which ends here
    // again, with the info and the rows on one Day).
    infoStale = false;
    rebuildRows();
    return;
  }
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
  infoFor = day;
  std::fill(std::begin(habitInfo), std::end(habitInfo), HabitInfo{});
  readMinutesToday = 0;
  if (day.valid && plannerShown()) {  // only the Planner header shows it
    const tasks::DayBounds bounds = tasks::dayBoundsUtc(day);
    uint32_t minutes = 0;
    reading::ReadingLog log(records::SdRecordIo::instance());
    if (log.minutesRead(bounds.from, bounds.to, minutes)) readMinutesToday = minutes;
  }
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
    const habits::WeekStrip strip = habits::weekStrip(ticked, day.today);
    habitInfo[i].week = strip.ticked;
    habitInfo[i].ticked = strip.ticked[habits::kWeekDays - 1];
    habitInfo[i].streak = strip.streak;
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

void TasksActivity::showMessage(StrId message) { showMessageText(I18N.get(message)); }

void TasksActivity::showMessageText(const char* text) {
  const std::string ok = tr(STR_OK_BUTTON);
  const char* options[] = {ok.c_str()};
  optionPopup.showMessage("", text, options, 1, 0, [](int) {});  // the popup copies the text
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
    case TaskResult::NoClock:
      showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
      return;
    case TaskResult::NewerSchema:
      showMessage(StrId::STR_TASKS_NEWER);
      return;
    case TaskResult::TooLarge:
    case TaskResult::DueOutOfRange:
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

// Add a habit: name (keyboard), then how it is ticked, then for a Linked Habit its amount. Back at any step
// creates nothing.
void TasksActivity::askHabitName() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_HABITS_NEW), std::string(),
                                                           kMaxTitleChars, InputType::Text);
  if (!keyboard) {
    LOG_ERR("TASKS", "OOM: keyboard (%u bytes)", static_cast<unsigned>(sizeof(KeyboardEntryActivity)));
    showMessage(StrId::STR_TASKS_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    askHabitLink(std::get<KeyboardResult>(result.data).text);
  });
}

void TasksActivity::askHabitLink(const std::string& habitName) {
  const bool blank = std::all_of(habitName.begin(), habitName.end(),
                                 [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; });
  if (blank) return;
  const std::string manual = tr(STR_HABITS_KIND_MANUAL);
  const std::string reading = tr(STR_HABITS_KIND_READING);
  const std::string focus = tr(STR_HABITS_KIND_FOCUS);
  const std::string expense = tr(STR_HABITS_KIND_EXPENSE);
  const char* options[] = {manual.c_str(), reading.c_str(), focus.c_str(), expense.c_str()};
  optionPopup.show(tr(STR_HABITS_KIND_TITLE), habitName.c_str(), options, 4, 0, [this, habitName](int choice) {
    if (choice == 1) {
      askHabitAmount(habitName, habits::LinkChoice::Reading);
    } else if (choice == 2) {
      askHabitAmount(habitName, habits::LinkChoice::Focus);
    } else if (choice == 3) {
      createHabit(habitName, habits::LinkChoice::Expense, habits::kExpenseLinkAmount);  // the threshold is fixed
    } else {
      createHabit(habitName, habits::LinkChoice::Manual, 0);
    }
  });
  requestUpdate();
}

void TasksActivity::askHabitAmount(const std::string& habitName, habits::LinkChoice choice) {
  const habits::AmountRange range = habits::amountRange(choice);
  const bool reading = choice == habits::LinkChoice::Reading;
  auto picker = makeUniqueNoThrow<IntervalSelectionActivity>(
      renderer, mappedInput, reading ? "HabitReadMinutes" : "HabitFocusSessions",
      reading ? StrId::STR_HABITS_PICK_MINUTES : StrId::STR_HABITS_PICK_SESSIONS, static_cast<int>(range.initial),
      static_cast<int>(range.min), static_cast<int>(range.max), range.smallStep, range.largeStep,
      reading ? StrId::STR_POMODORO_MINUTES_VALUE : StrId::STR_NONE_OPT);
  if (!picker) {
    LOG_ERR("TASKS", "OOM: amount selector (%u bytes)", static_cast<unsigned>(sizeof(IntervalSelectionActivity)));
    showMessage(StrId::STR_TASKS_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(picker), [this, habitName, choice](const ActivityResult& result) {
    if (result.isCancelled) return;
    createHabit(habitName, choice, static_cast<uint32_t>(std::get<IntervalResult>(result.data).value));
  });
}

void TasksActivity::createHabit(const std::string& habitName, habits::LinkChoice choice, uint32_t amount) {
  refreshClock();
  refreshHabitInfo();  // the Day may have changed while the name and amount were picked; reads the Tick files
  habits::HabitList::Result result;
  {
    RenderLock lock(*this);
    result = habits::addHabit(habitList, habitName, choice, amount, day.now, esp_random() & 0x3FFFFFFFu);
    rebuildRowsLocked();  // the new Habit is last in file order: the other rows keep their indexes
  }
  finishEdit();
  showHabitListResult(result);
  requestUpdate();
}

void TasksActivity::showHabitListResult(habits::HabitList::Result result) {
  switch (result) {
    case habits::HabitList::Result::Ok:
    case habits::HabitList::Result::BadTitle:
    case habits::HabitList::Result::BadLink:
    case habits::HabitList::Result::NotFound:
      break;
    case habits::HabitList::Result::CapReached:
      showMessage(StrId::STR_HABITS_LIMIT);
      break;
    case habits::HabitList::Result::NewerSchema:
      showMessage(StrId::STR_HABITS_NEWER);
      break;
    case habits::HabitList::Result::TooLarge:
    case habits::HabitList::Result::IoError:
      showMessage(StrId::STR_HABITS_ADD_FAILED);
      break;
    case habits::HabitList::Result::OutOfMemory:
      showMessage(StrId::STR_TASKS_NO_MEMORY);
      break;
  }
}

int TasksActivity::habitIndexOf(const std::string& id) const {
  const auto& all = habitList.habits();
  for (size_t i = 0; i < all.size(); ++i) {
    if (std::string_view(all[i].id.data(), all[i].id.size()) == id) return static_cast<int>(i);
  }
  return -1;
}

void TasksActivity::showHabitMenu(int habitIndex) {
  if (habitIndex < 0 || habitIndex >= static_cast<int>(habitList.habits().size())) return;
  const habits::Habit& habit = habitList.habits()[habitIndex];
  const std::string id(habit.id.data(), habit.id.size());
  const std::string title(habit.title.data(), habit.title.size());
  const std::string calendarLabel = tr(STR_HABITS_CALENDAR);
  const std::string deleteLabel = tr(STR_DELETE);
  const char* options[] = {calendarLabel.c_str(), deleteLabel.c_str()};
  optionPopup.show(tr(STR_HABITS_TITLE), title.c_str(), options, 2, 0, [this, id, title](int choice) {
    // The popup is replaced below, which destroys these captures: copy them first, use `self` after.
    TasksActivity* self = this;
    const std::string habitId = id;
    const std::string habitTitle = title;
    if (choice == 0) {
      const int index = self->habitIndexOf(habitId);  // the rows may have changed while the menu was open
      if (index >= 0) self->openHabit(index);
      return;
    }
    self->confirmDeleteHabit(habitId, habitTitle);
  });
  requestUpdate();
}

void TasksActivity::confirmDeleteHabit(const std::string& id, const std::string& title) {
  const std::string cancelLabel = tr(STR_CANCEL);
  const std::string deleteLabel = tr(STR_DELETE);
  const char* options[] = {cancelLabel.c_str(), deleteLabel.c_str()};
  requestUpdate();
  // Last: this replaces the menu's callback (and its captures) when called from it. The caption is the Habit.
  optionPopup.showMessage(title.c_str(), tr(STR_HABITS_DELETE_CONFIRM), options, 2, 0, [this, id](int choice) {
    TasksActivity* self = this;
    const std::string habitId = id;
    if (choice == 1) self->deleteHabit(habitId);
  });
}

void TasksActivity::deleteHabit(const std::string& id) {
  refreshClock();
  habits::HabitList::Result result;
  {
    RenderLock lock(*this);
    result = habitList.remove(id, day.now);
    dropRowsLocked();  // the Habit list was rebuilt: the rows point into it
  }
  refreshHabitInfo();  // the Habits after it moved up one index
  {
    RenderLock lock(*this);
    rebuildRowsLocked();
  }
  finishEdit();
  showHabitListResult(result);
  requestUpdate();
}

void TasksActivity::toggleDone(int taskIndex) {
  const tasks::Task& task = list.tasks()[taskIndex];
  const std::string id(task.id.data(), task.id.size());  // copied: the list is rebuilt below
  const bool done = !task.done;
  const bool ticked = tasks::tickedToday(task, day);  // as drawn: dayRolledOver() ran before this tap
  refreshClock();
  TaskResult result;
  std::optional<int64_t> rolledDue;
  {
    RenderLock lock(*this);
    // Ticking goes through the one tick (a recurring Task rolls forward); un-ticking a done Task reopens it, and
    // un-ticking a recurring Task ticked today puts its due date and pin back.
    if (ticked) {
      result = list.untick(id, day);
    } else {
      result = done ? list.tick(id, day, &rolledDue) : list.setDone(id, false, day.now);
    }
    rebuildRowsLocked();
  }
  finishEdit();
  showResult(result);
  if (result == TaskResult::Ok && rolledDue) {
    const std::string next = taskNextDueText(*rolledDue, day);
    showMessageText(next.c_str());
  }
  requestUpdate();
}

void TasksActivity::showTaskMenu(int taskIndex) {
  const tasks::Task& task = list.tasks()[taskIndex];
  const std::string id(task.id.data(), task.id.size());
  const std::string title(task.title.data(), task.title.size());
  const bool pinned = task.pinned;
  const std::string pinLabel = pinned ? tr(STR_TASKS_UNPIN) : tr(STR_TASKS_PIN);
  const std::string repeatLabel = tr(STR_TASKS_REPEAT);
  const std::string deleteLabel = tr(STR_DELETE);
  const char* options[] = {pinLabel.c_str(), repeatLabel.c_str(), deleteLabel.c_str()};
  optionPopup.show(tr(STR_HOME_TASKS), title.c_str(), options, 3, 0, [this, id, pinned](int choice) {
    // A new popup below replaces this callback and its captures: copy them first, use `self` after.
    TasksActivity* self = this;
    const std::string taskId = id;
    const bool wasPinned = pinned;
    if (choice == 1) {
      self->showRepeatMenu(taskId);
      return;
    }
    self->refreshClock();
    TaskResult result;
    {
      RenderLock lock(*self);
      result = choice == 0 ? self->list.setPinned(taskId, !wasPinned, self->day.now)
                           : self->list.remove(taskId, self->day.now);
      self->rebuildRowsLocked();
    }
    self->finishEdit();
    self->requestUpdate();
    self->showResult(result);
  });
  requestUpdate();
}

void TasksActivity::showRepeatMenu(const std::string& id) {
  const tasks::Task* task = list.find(id);
  if (!task) return;
  refreshClock();
  // Weekly and Monthly follow the due date, or today. With neither, a rule could not be placed: ask for the clock.
  if (!task->hasDue && !day.valid) {
    showMessage(StrId::STR_TASKS_SET_CLOCK_FIRST);
    return;
  }
  const tasks::RepeatMenu menu = tasks::repeatMenu(task->rep, task->hasDue ? task->due : day.today);
  const std::string title(task->title.data(), task->title.size());
  const uint16_t every = task->rep.kind == tasks::RepeatRule::Kind::Every ? task->rep.every : 2;
  const uint8_t weekdays = task->rep.kind == tasks::RepeatRule::Kind::Weekdays ? task->rep.weekdays : 0;

  char weekly[48];
  snprintf(weekly, sizeof(weekly), tr(STR_TASKS_REPEAT_WEEKLY), WeekdayPickerActivity::dayName(menu.weeklyDay));
  char monthly[48];
  snprintf(monthly, sizeof(monthly), tr(STR_TASKS_REPEAT_MONTHLY), static_cast<unsigned>(menu.monthDay));
  // The rows, in RepeatPreset order.
  const std::string none = tr(STR_TASKS_REPEAT_NONE);
  const std::string daily = tr(STR_TASKS_REPEAT_DAILY);
  const std::string everyN = tr(STR_TASKS_REPEAT_EVERY_N);
  const std::string workdays = tr(STR_TASKS_REPEAT_WORKDAYS);
  const std::string chooseDays = tr(STR_TASKS_REPEAT_CHOOSE_DAYS);
  const char* options[] = {none.c_str(),     daily.c_str(),      everyN.c_str(), weekly,
                           workdays.c_str(), chooseDays.c_str(), monthly};
  const int current = static_cast<int>(menu.current);
  requestUpdate();
  // Last: when called from the Task menu, this replaces that callback and its captures.
  optionPopup.show(tr(STR_TASKS_REPEATS), title.c_str(), options, 7, current,
                   [this, id, menu, every, weekdays](int choice) {
                     TasksActivity* self = this;
                     const std::string taskId = id;
                     const tasks::RepeatMenu picked = menu;
                     const auto preset = static_cast<tasks::RepeatPreset>(choice);
                     if (preset == tasks::RepeatPreset::EveryN) {
                       self->askEveryN(taskId, every);
                     } else if (preset == tasks::RepeatPreset::ChooseDays) {
                       self->askWeekdays(taskId, weekdays);
                     } else {
                       self->applyRepeat(taskId, tasks::presetRule(preset, picked));
                     }
                   });
}

void TasksActivity::askEveryN(const std::string& id, int initialDays) {
  auto picker = makeUniqueNoThrow<IntervalSelectionActivity>(renderer, mappedInput, "TaskRepeatEvery",
                                                             StrId::STR_TASKS_REPEAT_EVERY_TITLE, initialDays, 1, 365,
                                                             1, 7, StrId::STR_TASKS_DAYS_VALUE);
  if (!picker) {
    LOG_ERR("TASKS", "OOM: interval selector (%u bytes)", static_cast<unsigned>(sizeof(IntervalSelectionActivity)));
    showMessage(StrId::STR_TASKS_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(picker), [this, id](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto days = static_cast<uint16_t>(std::get<IntervalResult>(result.data).value);
    applyRepeat(id, tasks::presetRule(tasks::RepeatPreset::EveryN, tasks::RepeatMenu{}, days));
  });
}

void TasksActivity::askWeekdays(const std::string& id, uint8_t initialMask) {
  auto picker = makeUniqueNoThrow<WeekdayPickerActivity>(renderer, mappedInput, initialMask);
  if (!picker) {
    LOG_ERR("TASKS", "OOM: weekday picker (%u bytes)", static_cast<unsigned>(sizeof(WeekdayPickerActivity)));
    showMessage(StrId::STR_TASKS_NO_MEMORY);
    return;
  }
  startActivityForResult(std::move(picker), [this, id](const ActivityResult& result) {
    if (result.isCancelled) return;
    const auto mask = static_cast<uint16_t>(std::get<IntervalResult>(result.data).value);
    applyRepeat(id, tasks::presetRule(tasks::RepeatPreset::ChooseDays, tasks::RepeatMenu{}, mask));
  });
}

void TasksActivity::applyRepeat(const std::string& id, const tasks::RepeatRule& rule) {
  const tasks::Task* task = list.find(id);
  if (!task || tasks::sameRule(task->rep, rule)) return;  // gone, or nothing to change
  refreshClock();
  tasks::TaskEdit edit;
  edit.rep = rule;
  TaskResult result;
  {
    RenderLock lock(*this);
    result = list.update(id, edit, day.now, day);
    rebuildRowsLocked();
  }
  finishEdit();
  requestUpdate();
  showResult(result);
}

void TasksActivity::activateIndex(int index) {
  if (index < 0 || index >= static_cast<int>(rows.size())) return;
  nav.selected = index;
  app.clearTapFlash();
  if (dayRolledOver()) return;  // the rows moved under the finger: redraw first, ignore this tap
  const Row row = rows[index];
  switch (row.kind) {
    case RowKind::Add: {
      auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_TASKS_NEW), std::string(),
                                                               kMaxTitleChars, InputType::Text);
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
    case RowKind::HabitsHeader:
    case RowKind::HabitsFolded:
      toggleHabitsFold();
      return;
    case RowKind::Habit:
      toggleHabit(row.task);
      return;
    case RowKind::AddHabit:
      askHabitName();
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
  if (!hasMenu(kind)) return;
  app.clearTapFlash();
  if (dayRolledOver()) return;
  if (kind == RowKind::Habit) {
    showHabitMenu(rows[index].task);  // Calendar / Delete; a tap ticks it, the chevron opens the calendar
    return;
  }
  showTaskMenu(rows[index].task);
}

#if FREEINK_CAP_TOUCH
bool TasksActivity::canSwipeDelete(int index) const {
  return index >= 0 && index < static_cast<int>(rows.size()) && hasMenu(rows[index].kind);
}

void TasksActivity::swipeDelete(int index) { onRowLongPress(index); }
#endif

bool TasksActivity::handleCustomInput() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (!selectionShown) {
    const auto pressed = [this](const auto buttons) {
      return std::any_of(buttons.begin(), buttons.end(),
                         [this](const MappedInputManager::Button b) { return mappedInput.wasPressed(b); });
    };
    if (pressed(ButtonNavigator::getNextButtons()) || pressed(ButtonNavigator::getPreviousButtons())) {
      // The first Up or Down shows the selection on the first row instead of moving it.
      selectionShown = true;
      moveSelectionTo(0);
      return true;
    }
  }
  return handleChevronTap();
}

bool TasksActivity::handleChevronTap() {
#if FREEINK_CAP_TOUCH
  int x = 0;
  int y = 0;
  if (!mappedInput.hasTouch() || !mappedInput.wasScreenTapped(x, y)) return false;
  int habitRow = -1;
  {
    RenderLock lock(*this);
    fui::Interaction hit;
    fui::Interaction reveal;
    const bool onRow = routingReady() && app.hitPublished(x, y, ACTION_ROW, hit) && hit.value >= 0 &&
                       hit.value < static_cast<int>(rows.size()) && rows[hit.value].kind == RowKind::Habit;
    if (!onRow || x < hit.rect.right() - kChevronTapZone || app.hitPublished(x, y, ACTION_SWIPE_DELETE, reveal)) {
      return false;
    }
    habitRow = hit.value;
    // End the press the row saw, so the release is not also a tick.
    app.route(fui::InputSnapshot{.touchReleased = true, .touchX = -1, .touchY = -1});
  }
  app.clearTapFlash();
  if (dayRolledOver()) return true;
  activeNav().selected = habitRow;
  openHabit(rows[habitRow].task);
  return true;
#else
  return false;
#endif
}

// A chevron at the right end of every Habit row. Rows are found by probing the published hit table down the
// screen; a row whose swipe icon is open shows that icon instead.
void TasksActivity::drawOverlay() {
  if (!routingReady()) return;
  const int probeX = renderer.getScreenWidth() / 2;
  const int bottom = renderer.getScreenHeight();
  int y = 0;
  while (y < bottom) {
    fui::Interaction hit;
    if (!app.hitPublished(static_cast<int16_t>(probeX), static_cast<int16_t>(y), ACTION_ROW, hit)) {
      y += 8;
      continue;
    }
    y = hit.rect.bottom();
    fui::Interaction reveal;
    if (hit.value < 0 || hit.value >= static_cast<int>(rows.size())) continue;
    const Row row = rows[hit.value];
    const bool ink = !fui::hasState(hit.state, fui::StateSelected);  // a selected row is drawn inverted
    const int cx = hit.rect.right() - kChevronZone / 2;
    const int cy = hit.rect.y + hit.rect.height / 2;
    if (row.kind == RowKind::HabitsHeader) {
      drawChevron(renderer, cx, cy, /*down=*/SETTINGS.habitsFolded == 0, ink);
      if (SETTINGS.habitsFolded == 0) drawWeekLabels(hit.rect, cy, ink);
      continue;
    }
    if (row.kind == RowKind::HabitsFolded) {
      // One dot per Habit, filled when ticked today, at the right end of the line.
      int x = hit.rect.right() - kFoldMargin - foldStripWidth(foldDots);
      for (size_t i = 0; i < foldDots; ++i) {
        drawDot(renderer, x, cy - kFoldDot / 2, kFoldDot, habitInfo[i].ticked, ink);
        x += kFoldDot + kFoldDotGap;
      }
      continue;
    }
    if (row.kind != RowKind::Habit || row.task < 0 || row.task >= static_cast<int>(habits::kMaxHabits) ||
        app.hitPublished(static_cast<int16_t>(hit.rect.right() - 4), hit.rect.y + hit.rect.height / 2,
                         ACTION_SWIPE_DELETE, reveal)) {
      continue;
    }
    drawChevron(renderer, cx, cy, /*down=*/false, ink);
    const HabitInfo& info = habitInfo[row.task];
    // The streak in days, right-aligned against the chevron zone; the 7 dots to its left (oldest first, today last
    // and ringed). The heading row labels both columns (drawWeekLabels).
    char streakText[16];
    snprintf(streakText, sizeof(streakText), "%u", static_cast<unsigned>(info.streak));
    const int numberHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const int unitHeight = renderer.getLineHeight(SMALL_FONT_ID);
    // "days" goes under the number only when both lines fit the row (button-only rows are too short); the heading's
    // "Streak" label still names the column.
    const bool showUnit = numberHeight + unitHeight <= hit.rect.height;
    const int streakTop = cy - (showUnit ? numberHeight + unitHeight : numberHeight) / 2;
    const int streakRight = hit.rect.right() - kChevronZone;
    renderer.drawText(UI_10_FONT_ID,
                      streakRight - renderer.getTextWidth(UI_10_FONT_ID, streakText, EpdFontFamily::BOLD), streakTop,
                      streakText, ink, EpdFontFamily::BOLD);
    if (showUnit) {
      const char* unit = tr(STR_HABITS_DAYS);
      renderer.drawText(SMALL_FONT_ID, streakRight - renderer.getTextWidth(SMALL_FONT_ID, unit),
                        streakTop + numberHeight, unit, ink);
    }
    int x = hit.rect.right() - kChevronZone - kStreakSlot - kWeekStripWidth;
    for (int d = 0; d < habits::kWeekDays; ++d) {
      const int top = cy - kWeekDot / 2;
      drawDot(renderer, x, top, kWeekDot, info.week[d], ink);
      if (d == habits::kWeekDays - 1) {
        renderer.drawRoundedRect(x - kTodayRing, top - kTodayRing, kWeekDot + 2 * kTodayRing, kWeekDot + 2 * kTodayRing,
                                 1, kWeekDot / 2 + kTodayRing, ink);
      }
      x += kWeekDot + kWeekDotGap;
    }
  }
}

// Column labels on the open Habits heading: the weekday letter over each Day's dot (today's underlined) and
// "Streak" over the streak. Drawn only while Habit rows are shown and the clock gives the Days.
void TasksActivity::drawWeekLabels(const freeink::ui::Rect& rect, const int cy, const bool ink) {
  if (!day.valid || std::none_of(rows.begin(), rows.end(), [](const Row& r) { return r.kind == RowKind::Habit; })) {
    return;
  }
  const int lineHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int top = cy - lineHeight / 2;
  int x = rect.right() - kChevronZone - kStreakSlot - kWeekStripWidth;
  for (int d = 0; d < habits::kWeekDays; ++d) {
    char letter[8];
    const int weekday = tasks::weekdayOfDay(day.today - (habits::kWeekDays - 1 - d));
    monthnav::listItem(tr(STR_HABITS_WEEKDAYS), weekday, letter, sizeof(letter));
    const bool today = d == habits::kWeekDays - 1;
    const auto style = today ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int width = renderer.getTextWidth(SMALL_FONT_ID, letter, style);
    const int left = x + (kWeekDot - width) / 2;
    renderer.drawText(SMALL_FONT_ID, left, top, letter, ink, style);
    if (today) renderer.drawLine(left, top + lineHeight, left + width - 1, top + lineHeight, ink);
    x += kWeekDot + kWeekDotGap;
  }
  const char* label = tr(STR_HABITS_STREAK_LABEL);
  renderer.drawText(SMALL_FONT_ID, rect.right() - kChevronZone - renderer.getTextWidth(SMALL_FONT_ID, label), top,
                    label, ink);
}

void TasksActivity::toggleHabitsFold() {
  SETTINGS.habitsFolded = SETTINGS.habitsFolded != 0 ? 0 : 1;
  if (!SETTINGS.saveToFile()) LOG_ERR("TASKS", "Could not save the fold state");
  {
    // Only the rows change: the Habit info is already read, so no Tick file is touched (unless the save crossed
    // midnight: then finishEdit() reads it for the new Day).
    RenderLock lock(*this);
    rebuildRowsLocked();
  }
  finishEdit();
  requestUpdate();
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
  const int headerBand =
      metrics.headerHeight +
      (plannerShown() ? kDateBlockHeight + flyleafstyle::statStripHeight(renderer, UI_12_FONT_ID) : 0);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + headerBand),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;  // physical buttons stay in loop()
  if (!selectionShown) activeNav().selected = -1;  // a tap set it; nothing is drawn selected and Confirm does nothing
  syncListViewport(screen, props);
  applyFlyleafRowStyle(screen, props);
  // Section headings ("Overdue", "Today", "Done today") match the Habits heading: bold body text.
  props.headerText = screen.theme().bodyText;
  props.headerText.bold = true;
  // Habit rows end in the dots, the streak and a chevron; the folded line ends in its dots. Their (blank) value slot
  // reserves that room so the title stops before it.
  const bool haveHabitRow =
      std::any_of(rows.begin(), rows.end(), [](const Row& r) { return r.kind == RowKind::Habit; });
  const bool haveFoldLine =
      std::any_of(rows.begin(), rows.end(), [](const Row& r) { return r.kind == RowKind::HabitsFolded; });
  if (haveHabitRow) {
    props.valueInset = kChevronZone + kStreakSlot + kWeekStripWidth;
  } else if (haveFoldLine) {
    props.valueInset = foldStripWidth(foldDots) + kFoldMargin;
  }
  props.toggleCenterOnRow = true;
#if FREEINK_CAP_TOUCH
  configureSwipeDelete(screen, props);
#endif
  screen.list(props);
}

void TasksActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
