#include "PomodoroActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <memory>
#include <utility>
#include <variant>

#include "CrossPointSettings.h"
#ifdef SIMULATOR
#include <SimHalClock.h>
#endif
#include "activities/pomodoro/FocusIntentActivity.h"
#include "activities/pomodoro/PomodoroLayout.h"
#include "activities/util/IntervalSelectionActivity.h"
#include "components/FlyleafArc.h"
#include "components/FlyleafStyle.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "fontIds.h"
#include "records/JsonLine.h"
#include "records/SdRecordIo.h"
#include "tasks/TaskList.h"
#include "util/LocalUtcOffset.h"
#include "util/TaskDueText.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_PRIMARY = 1;
constexpr fui::ActionId ACTION_SECONDARY = 2;
constexpr fui::ActionId ACTION_SKIP = 3;
constexpr fui::ActionId ACTION_SETTINGS = 4;
constexpr fui::ActionId ACTION_CONTEXT = 7;
constexpr unsigned long STOP_HOLD_MS = 800;

void formatClock(char* buf, const size_t size, const int64_t epoch) {
#ifdef SIMULATOR  // the simulator's HalClock has no formatEpoch
  if (!simflyleaf::formatEpoch(buf, size, static_cast<time_t>(epoch), SETTINGS.clockFormat == 1)) buf[0] = '\0';
#else
  if (!HalClock::formatEpoch(buf, size, static_cast<time_t>(epoch), SETTINGS.clockFormat == 1)) buf[0] = '\0';
#endif
}
}  // namespace

PomodoroActivity::PomodoroActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Pomodoro", renderer, mappedInput), UiAppHost(renderer) {}

void PomodoroActivity::onEnter() {
  Activity::onEnter();
  confirmingStop = false;
  clockMissing = false;
  outcomePrompted = false;
  lastRevision = FOCUS.revision();
  lastMinutes = displayMinutes();
  resetUi();
  app.on(ACTION_PRIMARY, &PomodoroActivity::onActionEvent<&PomodoroActivity::primaryAction>, this);
  app.on(ACTION_SECONDARY, &PomodoroActivity::onActionEvent<&PomodoroActivity::secondaryAction>, this);
  app.on(ACTION_SKIP, &PomodoroActivity::onActionEvent<&PomodoroActivity::skipAction>, this);
  app.on(ACTION_SETTINGS, &PomodoroActivity::onActionEvent<&PomodoroActivity::openSettings>, this);
  app.on(ACTION_CONTEXT, &PomodoroActivity::onActionEvent<&PomodoroActivity::contextAction>, this);
  app.setScreen(&PomodoroActivity::screenTrampoline, this);
  requestUpdate();
}

int PomodoroActivity::displayMinutes() const {
  const FocusSession& session = FOCUS.session();
  if (session.phase() == FocusSession::Phase::Idle) return session.workMinutes();
  return static_cast<int>((session.remainingSeconds(FOCUS.now()) + 59) / 60);
}

const char* PomodoroActivity::primaryLabel(const FocusSession& session) const {
  if (session.phase() == FocusSession::Phase::Idle) return tr(STR_POMODORO_START);
  if (confirmingStop) return tr(STR_CANCEL);
  switch (session.status()) {
    case FocusSession::Status::Running:
      return tr(STR_POMODORO_PAUSE);
    case FocusSession::Status::Paused:
      return tr(STR_POMODORO_RESUME);
    case FocusSession::Status::AwaitingNext:
      return session.phase() == FocusSession::Phase::Work ? tr(STR_POMODORO_START_BREAK) : tr(STR_POMODORO_START_WORK);
  }
  return "";
}

bool PomodoroActivity::canSkip(const FocusSession& session) {
  return session.phase() != FocusSession::Phase::Idle && session.status() != FocusSession::Status::AwaitingNext;
}

void PomodoroActivity::primaryAction() {
  if (confirmingStop) {
    confirmingStop = false;
    requestUpdate();
    return;
  }
  const FocusSession& session = FOCUS.session();
  clockMissing = false;
  if (session.phase() == FocusSession::Phase::Idle) {
    clockMissing = !FOCUS.startWork();
  } else {
    switch (session.status()) {
      case FocusSession::Status::Running:
        FOCUS.pause();
        break;
      case FocusSession::Status::Paused:
        FOCUS.resume();
        break;
      case FocusSession::Status::AwaitingNext:
        clockMissing = !FOCUS.startNext();
        break;
    }
  }
  requestUpdate();
}

void PomodoroActivity::secondaryAction() {
  if (FOCUS.session().phase() == FocusSession::Phase::Idle) return;
  if (!confirmingStop) {
    confirmingStop = true;
  } else {
    confirmingStop = false;
    FOCUS.stop();
  }
  requestUpdate();
}

void PomodoroActivity::skipAction() {
  if (!canSkip(FOCUS.session())) return;
  confirmingStop = false;
  FOCUS.skip();
  requestUpdate();
}

void PomodoroActivity::editLength(const char* const activityName, const StrId titleId, const int current,
                                  const int maxValue, const bool work) {
  auto selector = makeLengthSelector(activityName, titleId, current, maxValue);
  if (!selector) return;
  startActivityForResult(std::move(selector), [this, work](const ActivityResult& result) {
    bool duplicate = false;
    if (!result.isCancelled) {
      PomodoroSettings next = FOCUS.settings();
      const uint32_t minutes = std::get<IntervalResult>(result.data).value;
      const auto edited = work ? next.setWorkMinutes(minutes) : next.setBreakMinutes(minutes);
      if (edited == PomodoroSettings::SetResult::Changed) FOCUS.updateSettings(next);
      duplicate = edited == PomodoroSettings::SetResult::Duplicate;
    }
    lastRevision = FOCUS.revision();
    lastMinutes = displayMinutes();
    requestUpdate();
    if (duplicate) showNotice(StrId::STR_POMODORO_ALREADY_SAVED);
  });
}

void PomodoroActivity::editWorkLength() {
  editLength("PomodoroWorkLength", StrId::STR_POMODORO_WORK_LENGTH, FOCUS.settings().workMinutes(),
             PomodoroSettings::kMaxWorkMinutes, true);
}

void PomodoroActivity::editBreakLength() {
  editLength("PomodoroBreakLength", StrId::STR_POMODORO_BREAK_LENGTH, FOCUS.settings().breakMinutes(),
             PomodoroSettings::kMaxBreakMinutes, false);
}

// Switching goes through the settings update path, so a running or paused phase keeps its length.
void PomodoroActivity::editPreset() {
  const PomodoroSettings& current = FOCUS.settings();
  const size_t count = current.presetCount;
  const bool canAdd = count < PomodoroSettings::kMaxPresets;
  // OptionPopup copies the strings, so these buffers only need to outlive show().
  char optionText[PomodoroSettings::kMaxPresets][16];
  char deleteText[32];
  const char* options[PomodoroSettings::kMaxPresets + 2];
  for (size_t i = 0; i < count; i++) {
    snprintf(optionText[i], sizeof(optionText[i]), tr(STR_POMODORO_PRESET_VALUE),
             static_cast<unsigned int>(current.presets[i].workMinutes),
             static_cast<unsigned int>(current.presets[i].breakMinutes));
    options[i] = optionText[i];
  }
  int optionCount = static_cast<int>(count);
  // Rows: the Presets, then Add (only while there is room), then Delete.
  const int addRow = canAdd ? optionCount : -1;
  if (canAdd) options[optionCount++] = tr(STR_POMODORO_PRESET_ADD);
  const int deleteRow = optionCount;
  snprintf(deleteText, sizeof(deleteText), tr(STR_POMODORO_PRESET_DELETE),
           static_cast<unsigned int>(current.workMinutes()), static_cast<unsigned int>(current.breakMinutes()));
  options[optionCount++] = deleteText;
  optionPopup.show(tr(STR_POMODORO_PRESET), options, optionCount, static_cast<int>(current.selected),
                   [this, addRow, deleteRow](int choice) {
                     const PomodoroSettings& settings = FOCUS.settings();
                     if (choice < 0) return;
                     if (choice == deleteRow) {
                       confirmDeletePreset();  // replaces this callback: last use of its captures
                       return;
                     }
                     if (choice == addRow) {
                       addPreset();
                       return;
                     }
                     if (static_cast<uint8_t>(choice) == settings.selected) return;  // already selected
                     PomodoroSettings next = settings;
                     next.selectPreset(static_cast<uint32_t>(choice));
                     FOCUS.updateSettings(next);
                     lastRevision = FOCUS.revision();
                     lastMinutes = displayMinutes();
                     requestUpdate();
                   });
  requestUpdate();
}

// Delete row: a confirm popup (Cancel first), or a message when only one Preset is left.
void PomodoroActivity::confirmDeletePreset() {
  const PomodoroSettings& current = FOCUS.settings();
  if (current.presetCount <= 1) {
    showNotice(StrId::STR_POMODORO_KEEP_ONE);
    requestUpdate();
    return;
  }
  char title[32];
  snprintf(title, sizeof(title), tr(STR_POMODORO_PRESET_DELETE_CONFIRM),
           static_cast<unsigned int>(current.workMinutes()), static_cast<unsigned int>(current.breakMinutes()));
  const std::string cancel = tr(STR_CANCEL);
  const std::string remove = tr(STR_DELETE);
  const char* options[] = {cancel.c_str(), remove.c_str()};
  optionPopup.show(title, options, 2, 0, [this](int choice) {
    if (choice != 1) return;
    PomodoroSettings next = FOCUS.settings();
    if (next.deleteSelected() != PomodoroSettings::DeleteResult::Deleted) return;
    FOCUS.updateSettings(next);
    lastRevision = FOCUS.revision();
    lastMinutes = displayMinutes();
    requestUpdate();
  });
  requestUpdate();
}

// Work slider, then Break slider, both starting at the selected Preset. Cancelling either creates nothing.
void PomodoroActivity::addPreset() {
  const PomodoroSettings& current = FOCUS.settings();
  auto selector = makeLengthSelector("PomodoroAddWork", StrId::STR_POMODORO_WORK_LENGTH, current.workMinutes(),
                                     PomodoroSettings::kMaxWorkMinutes);
  if (!selector) return;
  startActivityForResult(std::move(selector), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      requestUpdate();
      return;
    }
    addPresetBreak(std::get<IntervalResult>(result.data).value);
  });
}

void PomodoroActivity::addPresetBreak(const uint32_t workMinutes) {
  const PomodoroSettings& current = FOCUS.settings();
  auto selector = makeLengthSelector("PomodoroAddBreak", StrId::STR_POMODORO_BREAK_LENGTH, current.breakMinutes(),
                                     PomodoroSettings::kMaxBreakMinutes);
  if (!selector) return;
  startActivityForResult(std::move(selector), [this, workMinutes](const ActivityResult& result) {
    if (result.isCancelled) {
      requestUpdate();
      return;
    }
    PomodoroSettings next = FOCUS.settings();
    const auto added = next.addPreset(workMinutes, std::get<IntervalResult>(result.data).value);
    if (added != PomodoroSettings::AddResult::Full) FOCUS.updateSettings(next);
    lastRevision = FOCUS.revision();
    lastMinutes = displayMinutes();
    requestUpdate();
    if (added == PomodoroSettings::AddResult::Duplicate) showNotice(StrId::STR_POMODORO_ALREADY_SAVED);
  });
}

std::unique_ptr<IntervalSelectionActivity> PomodoroActivity::makeLengthSelector(const char* const activityName,
                                                                                const StrId titleId, const int current,
                                                                                const int maxValue) {
  auto selector = makeUniqueNoThrow<IntervalSelectionActivity>(renderer, mappedInput, activityName, titleId, current,
                                                               PomodoroSettings::kMinMinutes, maxValue, 1, 5,
                                                               StrId::STR_POMODORO_MINUTES_VALUE);
  if (!selector) {
    LOG_ERR("POM", "OOM: length selector (%u bytes)", static_cast<unsigned>(sizeof(IntervalSelectionActivity)));
    requestUpdate();
  }
  return selector;
}

// showMessage replaces the running popup callback and destroys its captures (`this`): callers must not use
// their captures after this.
void PomodoroActivity::showNotice(const StrId messageId) {
  const std::string ok = tr(STR_OK_BUTTON);
  const char* okOption[] = {ok.c_str()};
  optionPopup.showMessage("", I18N.get(messageId), okOption, 1, 0, [](int) {});
}

void PomodoroActivity::editSound() {
  const PomodoroSettings& current = FOCUS.settings();
  auto selector = makeUniqueNoThrow<IntervalSelectionActivity>(
      renderer, mappedInput, "PomodoroSoundRepeats", StrId::STR_POMODORO_SOUND_REPEATS,
      current.soundOn ? current.soundRepeats : 0, 0, PomodoroSettings::kMaxSoundRepeats, 1, 3,
      StrId::STR_POMODORO_SOUND_REPEATS_VALUE, false, StrId::STR_NONE_OPT, StrId::STR_STATE_OFF);
  if (!selector) {
    LOG_ERR("POM", "OOM: sound selector (%u bytes)", static_cast<unsigned>(sizeof(IntervalSelectionActivity)));
    return;
  }
  startActivityForResult(std::move(selector), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      PomodoroSettings next = FOCUS.settings();
      const uint32_t repeats = std::get<IntervalResult>(result.data).value;
      next.soundOn = repeats > 0;
      // Off keeps the last count, so turning sound back on starts from it.
      if (repeats > 0) next.soundRepeats = PomodoroSettings::clampSoundRepeats(repeats);
      FOCUS.updateSettings(next);
      FOCUS.previewCue();
    }
    lastRevision = FOCUS.revision();
    lastMinutes = displayMinutes();
    requestUpdate();
  });
}

bool PomodoroActivity::hasContextAction() const { return FOCUS.outcomePending() || FOCUS.canSetIntent(); }

const char* PomodoroActivity::contextLabel() const {
  return FOCUS.outcomePending() ? tr(STR_FOCUS_OUTCOME) : tr(STR_FOCUS_INTENT);
}

void PomodoroActivity::contextAction() {
  if (FOCUS.outcomePending()) {
    showOutcomePopup();
  } else if (FOCUS.canSetIntent()) {
    openIntentPicker();
  }
}

void PomodoroActivity::openIntentPicker() {
  auto picker = makeUniqueNoThrow<FocusIntentActivity>(renderer, mappedInput);
  if (!picker) {
    LOG_ERR("POM", "OOM: intent picker (%u bytes)", static_cast<unsigned>(sizeof(FocusIntentActivity)));
    return;
  }
  startActivityForResult(std::move(picker), [this](const ActivityResult&) {
    lastRevision = FOCUS.revision();
    requestUpdate();
  });
}

// Done / Partly / Not done. Backing out keeps the question open (the Outcome button asks again).
void PomodoroActivity::showOutcomePopup() {
  const char* options[3] = {tr(STR_FOCUS_OUTCOME_DONE), tr(STR_FOCUS_OUTCOME_PARTLY), tr(STR_FOCUS_OUTCOME_NOT)};
  const std::string taskId = FOCUS.outcomeTaskId();
  const std::string intent = FOCUS.shownIntent();
  optionPopup.show(tr(STR_FOCUS_OUTCOME_TITLE), intent.c_str(), options, 3, 0, [this, taskId, intent](int choice) {
    static constexpr focuslog::Outcome kOutcomes[3] = {focuslog::Outcome::Done, focuslog::Outcome::Partly,
                                                       focuslog::Outcome::NotDone};
    if (choice < 0 || choice > 2) return;
    const bool saved = FOCUS.answerOutcome(kOutcomes[choice]);
    lastRevision = FOCUS.revision();
    if (!saved) return;  // still pending: the Outcome button asks again
    // A Task is only ever ticked after asking.
    if (choice == 0 && !taskId.empty()) askMarkTaskDone(taskId, intent);
  });
  requestUpdate();
}

void PomodoroActivity::askMarkTaskDone(const std::string& taskId, const std::string& title) {
  const char* options[2] = {tr(STR_YES), tr(STR_NO)};
  // The caller's strings live in the Outcome callback that show() replaces: keep own copies until it returns.
  const std::string titleCopy = title;
  optionPopup.show(tr(STR_FOCUS_MARK_TASK), titleCopy.c_str(), options, 2, 0, [this, taskId](int choice) {
    if (choice != 0) return;
    const int64_t now = FocusService::now();
    const tasks::DayContext day = tasks::makeDayContext(now, localUtcOffsetSeconds(now));
    tasks::TaskList list(records::SdRecordIo::instance());
    std::optional<int64_t> rolledDue;  // set only when a recurring Task rolled forward
    const bool loaded = list.load();
    const auto result = loaded ? list.tick(taskId, day, &rolledDue) : tasks::TaskList::Result::IoError;
    std::string text;
    if (result == tasks::TaskList::Result::NoClock) {
      text = tr(STR_TASKS_SET_CLOCK_FIRST);
    } else if (result != tasks::TaskList::Result::Ok) {
      LOG_ERR("POM", "Could not mark the Task done");
    } else if (rolledDue) {
      text = taskNextDueText(*rolledDue, day);
    }
    if (text.empty()) return;
    const std::string ok = tr(STR_OK_BUTTON);
    const char* okOption[] = {ok.c_str()};
    // showMessage replaces this callback and destroys its captures (`this`): it must be the last thing used from them.
    requestUpdate();
    optionPopup.showMessage("", text.c_str(), okOption, 1, 0, [](int) {});
  });
}

// The one place that formats the setting values; the popup rows and the settings line reuse these strings.
void PomodoroActivity::formatSettingLabels() {
  const PomodoroSettings& settings = FOCUS.settings();
  const auto work = static_cast<unsigned int>(settings.workMinutes());
  const auto brk = static_cast<unsigned int>(settings.breakMinutes());
  snprintf(presetValue, sizeof(presetValue), tr(STR_POMODORO_PRESET_VALUE), work, brk);
  snprintf(workValue, sizeof(workValue), tr(STR_POMODORO_MINUTES_VALUE), work);
  snprintf(breakValue, sizeof(breakValue), tr(STR_POMODORO_MINUTES_VALUE), brk);
  if (settings.soundOn) {
    snprintf(soundValue, sizeof(soundValue), tr(STR_POMODORO_SOUND_REPEATS_VALUE),
             static_cast<unsigned int>(settings.soundRepeats));
  } else {
    snprintf(soundValue, sizeof(soundValue), "%s", tr(STR_STATE_OFF));
  }
  snprintf(workLabel, sizeof(workLabel), "%s %u", tr(STR_POMODORO_WORK), work);
  snprintf(breakLabel, sizeof(breakLabel), "%s %u", tr(STR_POMODORO_BREAK), brk);
  snprintf(soundLabel, sizeof(soundLabel), "%s %s", tr(STR_POMODORO_SOUND), soundValue);
  snprintf(settingsLineText, sizeof(settingsLineText), "%s · %s · %s", workLabel, breakLabel, soundLabel);
  snprintf(settingsShortText, sizeof(settingsShortText), tr(STR_POMODORO_SETTINGS_SHORT), work, brk, soundLabel);
}

void PomodoroActivity::openSettings() {
  formatSettingLabels();
  // One row per setting: its name, its formatted value and the editor the row opens.
  struct SettingRow {
    StrId name;
    const char* value;
    void (PomodoroActivity::*edit)();
  };
  const SettingRow table[] = {
      {StrId::STR_POMODORO_PRESET, presetValue, &PomodoroActivity::editPreset},
      {StrId::STR_POMODORO_WORK_LENGTH, workValue, &PomodoroActivity::editWorkLength},
      {StrId::STR_POMODORO_BREAK_LENGTH, breakValue, &PomodoroActivity::editBreakLength},
      {StrId::STR_POMODORO_SOUND, soundValue, &PomodoroActivity::editSound},
  };
  constexpr int kRows = static_cast<int>(sizeof(table) / sizeof(table[0]));
  static_assert(kRows == kSettingRows, "settingRows holds one buffer per setting");
  const char* options[kRows];
  void (PomodoroActivity::* edits[kRows])();
  for (int i = 0; i < kRows; i++) {
    snprintf(settingRows[i], sizeof(settingRows[i]), tr(STR_POMODORO_SETTING_ROW), I18N.get(table[i].name),
             table[i].value);
    options[i] = settingRows[i];
    edits[i] = table[i].edit;
  }
  // OptionPopup copies the strings; each row closes the popup and opens that setting's existing editor.
  optionPopup.show(tr(STR_POMODORO_SETTINGS), options, kRows, 0, [this, edits](const int index) {
    if (index >= 0 && index < kRows) (this->*edits[index])();
  });
  requestUpdate();
}

void PomodoroActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  const auto route = routeTouch(mappedInput);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) return;

  // Hold Confirm stops the session; the long press suppresses the release.
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, STOP_HOLD_MS)) {
    if (FOCUS.session().phase() != FocusSession::Phase::Idle) {
      confirmingStop = false;
      FOCUS.stop();
      requestUpdate();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    primaryAction();
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    if (canSkip(FOCUS.session())) {
      skipAction();
    } else if (hasContextAction()) {
      contextAction();
    }
    return;
  }

  // Hold Left opens Sound; the long press suppresses the release, so Preset does not also open.
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Left, STOP_HOLD_MS)) {
    editSound();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    editPreset();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    editWorkLength();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    editBreakLength();
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (confirmingStop) {
      confirmingStop = false;
      requestUpdate();
    } else {
      // The focus service keeps the timer running without this screen.
      activityManager.goHome();
    }
    return;
  }

  // Redraw on state change and when the displayed minute changes: never per second.
  // The Outcome question opens once when a work phase ends while this screen is showing.
  if (!FOCUS.outcomePending()) {
    outcomePrompted = false;
  } else if (!outcomePrompted) {
    outcomePrompted = true;
    showOutcomePopup();
    return;
  }
  const uint32_t revision = FOCUS.revision();
  const int minutes = displayMinutes();
  if (revision != lastRevision || minutes != lastMinutes) {
    lastRevision = revision;
    lastMinutes = minutes;
    requestUpdate();
  }
}

void PomodoroActivity::screenTrampoline(UiScreen& screen, void* user) {
  static_cast<PomodoroActivity*>(user)->buildScreen(screen);
}

void PomodoroActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});

  const FocusSession session = FOCUS.session();  // small copy: the loop task may advance it meanwhile
  const int64_t now = FOCUS.now();
  const bool idle = session.phase() == FocusSession::Phase::Idle;
  const bool paused = !idle && session.status() == FocusSession::Status::Paused;
  const bool awaiting = !idle && session.status() == FocusSession::Status::AwaitingNext;
  const bool touch = mappedInput.hasTouch();
  const bool skippable = canSkip(session);
  const bool showCompleted = !idle;
  const bool contextual = touch && hasContextAction();
  intentLineText[0] = '\0';
  if (!FOCUS.shownIntent().empty()) {
    const std::string cut = records::truncateUtf8(FOCUS.shownIntent(), 60);
    snprintf(intentLineText, sizeof(intentLineText), tr(STR_FOCUS_INTENT_LINE), cut.c_str());
  }
  const bool showIntent = intentLineText[0] != '\0';
  snprintf(completedText, sizeof(completedText), tr(STR_POMODORO_COMPLETED), static_cast<int>(session.completedWork()));

  // The open countdown ring with its labels inside, the info lines, and (with touch) the buttons: drawn straight to
  // the renderer and published as hit boxes. Handheld: ring on top, buttons below. Desk: the ring on
  // the left, a 2 px rule, the info and buttons on the right.
  const bool desk = renderer.getScreenWidth() > renderer.getScreenHeight();
  const int smallLine = renderer.getLineHeight(SMALL_FONT_ID);
  const int heroLine = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const fui::Rect bodyRect = screen.body();
  const pomodorolayout::Box body{bodyRect.x, bodyRect.y, bodyRect.width, bodyRect.height};

  // The label above the minutes: the phase in capitals, or PAUSED.
  const char* phaseWord = tr(STR_POMODORO_WORK);
  if (paused) {
    phaseWord = tr(STR_POMODORO_PAUSED);
  } else if (!idle && session.phase() == FocusSession::Phase::Break) {
    phaseWord = tr(STR_POMODORO_BREAK);
  }
  snprintf(phaseText, sizeof(phaseText), "%s", phaseWord);
  // One clock reading for the number and the ring, so both show the same minute.
  const pomodorolayout::RingState state =
      pomodorolayout::ringState(idle, awaiting, session.workMinutes(), static_cast<long>(session.phaseLengthSeconds()),
                                static_cast<long>(session.remainingSeconds(now)));
  statusText[0] = '\0';
  if (awaiting) {
    snprintf(bigText, sizeof(bigText), "%s", tr(STR_POMODORO_ENDED));
    formatClock(clockText, sizeof(clockText), session.endTime());
    snprintf(statusText, sizeof(statusText), tr(STR_POMODORO_ENDED_AT), clockText);
  } else {
    snprintf(bigText, sizeof(bigText), tr(STR_POMODORO_MINUTES_LEFT), state.minutesLeft);
    if (!idle && !paused) {
      formatClock(clockText, sizeof(clockText), now + session.remainingSeconds(now));
      snprintf(statusText, sizeof(statusText), tr(STR_POMODORO_ENDS_AT), clockText);
    } else if (idle && now == 0) {
      snprintf(statusText, sizeof(statusText), "%s", tr(STR_POMODORO_NO_CLOCK));
    }
  }
  // A failed start shows the reason in any state; an open stop confirmation takes the line last.
  if (clockMissing) snprintf(statusText, sizeof(statusText), "%s", tr(STR_POMODORO_NO_CLOCK));
  if (confirmingStop) snprintf(statusText, sizeof(statusText), "%s", tr(STR_POMODORO_STOP_PROMPT));

  formatSettingLabels();
  snprintf(lengthHintText, sizeof(lengthHintText), tr(STR_POMODORO_LENGTH_HINT), workLabel, breakLabel);
  flyleafstyle::asciiCapitals(phaseText, phaseText, sizeof(phaseText));

  // Info lines (SMALL): the intent, the completed count and, without touch, the button hints.
  const char* metaLines[4];
  int metaCount = 0;
  if (showIntent) metaLines[metaCount++] = intentLineText;
  if (showCompleted) metaLines[metaCount++] = completedText;
  if (!touch && !idle) metaLines[metaCount++] = tr(STR_POMODORO_HOLD_STOP);
  if (!touch) metaLines[metaCount++] = lengthHintText;
  const int metaLineH = smallLine + 4;
  const int metaH = metaCount * metaLineH;

  struct Secondary {
    const char* label;
    fui::ActionId action;
  };
  Secondary secondary[pomodorolayout::kMaxSessionActions];
  int secondaryCount = 0;
  if (touch) {
    pomodorolayout::SessionAction kinds[pomodorolayout::kMaxSessionActions];
    const int n = pomodorolayout::sessionActions(idle, skippable, contextual, kinds);
    for (int i = 0; i < n; ++i) {
      switch (kinds[i]) {
        case pomodorolayout::SessionAction::Skip:
          secondary[secondaryCount++] = {tr(STR_POMODORO_SKIP), ACTION_SKIP};
          break;
        case pomodorolayout::SessionAction::Stop:
          secondary[secondaryCount++] = {confirmingStop ? tr(STR_POMODORO_STOP_CONFIRM) : tr(STR_POMODORO_STOP),
                                         ACTION_SECONDARY};
          break;
        case pomodorolayout::SessionAction::Context:
          secondary[secondaryCount++] = {contextLabel(), ACTION_CONTEXT};
          break;
      }
    }
  }
  const int buttonsH = touch ? pomodorolayout::buttonsHeight(desk, secondaryCount) : 0;
  const pomodorolayout::Layout layout = pomodorolayout::compute(body, desk, metaH, buttonsH);

  // The ring. Its arc is whole minutes left over the phase's minutes, so it moves only when the number does.
  const int endLabelH = smallLine + 6;
  const pomodorolayout::Ring ring =
      pomodorolayout::fitRing(layout.ringArea, endLabelH, pomodorolayout::thickness(desk));
  if (ring.outerR > 0) {
    const int trackR = ring.outerR - ring.thickness / 2 + 1;
    flyleafstyle::thickArc(renderer, ring.cx, ring.cy, trackR, flyleafstyle::kRuleThickness, flyleafarc::kStartDeg,
                           flyleafarc::kSweepDeg);
    flyleafstyle::thickArc(renderer, ring.cx, ring.cy, ring.outerR, ring.thickness, flyleafarc::kStartDeg,
                           flyleafarc::sweepForMinutes(state.minutesLeft, state.phaseMinutes));
    for (int i = 0; i <= flyleafarc::kTickSegments; ++i) {
      const int deg = flyleafarc::tickAngle(i);
      const auto from = flyleafarc::pointAt(ring.cx, ring.cy, ring.outerR + 3, deg);
      const auto to = flyleafarc::pointAt(ring.cx, ring.cy, ring.outerR + 10, deg);
      renderer.drawLine(from.x, from.y, to.x, to.y, 2, true);
    }
    // "0" and the phase length under the two ends of the gap.
    char endText[12];
    const int endY = ring.cy + ring.outerR * 7071 / 10000 + 6;
    const int midR = ring.outerR - ring.thickness / 2;
    const auto startEnd = flyleafarc::pointAt(ring.cx, ring.cy, midR, flyleafarc::kStartDeg);
    const auto stopEnd =
        flyleafarc::pointAt(ring.cx, ring.cy, midR, flyleafarc::endAngle(flyleafarc::kStartDeg, flyleafarc::kSweepDeg));
    snprintf(endText, sizeof(endText), "0");
    renderer.drawText(SMALL_FONT_ID, startEnd.x - renderer.getTextWidth(SMALL_FONT_ID, endText) / 2, endY, endText,
                      true, EpdFontFamily::REGULAR);
    snprintf(endText, sizeof(endText), "%d", state.phaseMinutes);
    renderer.drawText(SMALL_FONT_ID, stopEnd.x - renderer.getTextWidth(SMALL_FONT_ID, endText) / 2, endY, endText, true,
                      EpdFontFamily::REGULAR);

    // Inside: the label, the minutes (the hero) and the status line, centered on the ring.
    const int innerW = 2 * (ring.outerR - ring.thickness) - 16;
    flyleafstyle::fitInPlace(renderer, NOTOSANS_18_FONT_ID, EpdFontFamily::REGULAR, bigText, sizeof(bigText), innerW);
    flyleafstyle::fitInPlace(renderer, SMALL_FONT_ID, EpdFontFamily::REGULAR, statusText, sizeof(statusText), innerW);
    const int stackH = smallLine + heroLine + (statusText[0] != '\0' ? smallLine : 0);
    int y = ring.cy - stackH / 2;
    const int labelW =
        renderer.getTextAdvanceX(SMALL_FONT_ID, phaseText, EpdFontFamily::REGULAR, flyleafstyle::kTracking);
    flyleafstyle::sectionLabel(renderer, SMALL_FONT_ID, ring.cx - std::min(labelW, innerW) / 2,
                               y + renderer.getFontAscenderSize(SMALL_FONT_ID), phaseText, innerW);
    y += smallLine;
    const int bigW = renderer.getTextWidth(NOTOSANS_18_FONT_ID, bigText, EpdFontFamily::REGULAR);
    renderer.drawText(NOTOSANS_18_FONT_ID, ring.cx - bigW / 2, y, bigText, true, EpdFontFamily::REGULAR);
    y += heroLine;
    if (statusText[0] != '\0') {
      const int statusW = renderer.getTextWidth(SMALL_FONT_ID, statusText, EpdFontFamily::REGULAR);
      renderer.drawText(SMALL_FONT_ID, ring.cx - statusW / 2, y, statusText, true, EpdFontFamily::REGULAR);
    }
  }

  if (desk) renderer.fillRect(layout.rule.x, layout.rule.y, layout.rule.w, layout.rule.h, true);

  // The info lines: centered under the ring on the handheld, left aligned in the desk's right column.
  for (int i = 0; i < metaCount; ++i) {
    char fitted[96];
    snprintf(fitted, sizeof(fitted), "%s", metaLines[i]);
    flyleafstyle::fitInPlace(renderer, SMALL_FONT_ID, EpdFontFamily::REGULAR, fitted, sizeof(fitted), layout.meta.w);
    const int textW = renderer.getTextWidth(SMALL_FONT_ID, fitted, EpdFontFamily::REGULAR);
    const int x = desk ? layout.meta.x : layout.meta.x + (layout.meta.w - textW) / 2;
    renderer.drawText(SMALL_FONT_ID, x, layout.meta.y + i * metaLineH, fitted, true, EpdFontFamily::REGULAR);
  }

  if (!touch) return;
  auto& frame = screen.frame();
  const auto publish = [&frame](const pomodorolayout::Box& box, const fui::ActionId action) {
    if (box.w <= 0 || box.h <= 0) return;
    frame.hit(fui::makeRect(box.x, box.y, box.w, box.h), action, static_cast<int16_t>(0), fui::InputTouch);
  };
  // The settings line on top, then one black main button, then the outlined session actions.
  const pomodorolayout::Box lineBox = pomodorolayout::settingsLineCell(layout.buttons, desk);
  if (lineBox.w > 0 && lineBox.h > 0) {
    flyleafstyle::card(renderer, lineBox.x, lineBox.y, lineBox.w, lineBox.h, false, flyleafstyle::kSmallCardRadius);
    constexpr int kPad = 12;
    const int editW = renderer.getTextWidth(SMALL_FONT_ID, tr(STR_POMODORO_EDIT), EpdFontFamily::BOLD);
    const int textY = lineBox.y + (lineBox.h - smallLine) / 2;
    const int availW = std::max(0, lineBox.w - 3 * kPad - editW);
    const int fullW = renderer.getTextWidth(SMALL_FONT_ID, settingsLineText, EpdFontFamily::REGULAR);
    const int shortW = renderer.getTextWidth(SMALL_FONT_ID, settingsShortText, EpdFontFamily::REGULAR);
    const char* lineText = settingsLineText;
    switch (pomodorolayout::settingsTextForm(fullW, shortW, availW)) {
      case pomodorolayout::SettingsTextForm::Full:
        break;
      case pomodorolayout::SettingsTextForm::Short:
        lineText = settingsShortText;
        break;
      case pomodorolayout::SettingsTextForm::Clip:
        // Even the short form overflows: cut it with an ellipsis.
        flyleafstyle::fitInPlace(renderer, SMALL_FONT_ID, EpdFontFamily::REGULAR, settingsShortText,
                                 sizeof(settingsShortText), availW);
        lineText = settingsShortText;
        break;
    }
    renderer.drawText(SMALL_FONT_ID, lineBox.x + kPad, textY, lineText, true, EpdFontFamily::REGULAR);
    renderer.drawText(SMALL_FONT_ID, lineBox.x + lineBox.w - kPad - editW, textY, tr(STR_POMODORO_EDIT), true,
                      EpdFontFamily::BOLD);
    publish(lineBox, ACTION_SETTINGS);
  }
  const pomodorolayout::Box primaryBox = pomodorolayout::primaryCell(layout.buttons, desk);
  flyleafstyle::primaryButton(renderer, primaryBox.x, primaryBox.y, primaryBox.w, primaryBox.h, primaryLabel(session),
                              false);
  publish(primaryBox, ACTION_PRIMARY);
  for (int i = 0; i < secondaryCount; ++i) {
    const pomodorolayout::Box cell = pomodorolayout::actionCell(layout.buttons, desk, i, secondaryCount);
    flyleafstyle::secondaryButton(renderer, cell.x, cell.y, cell.w, cell.h, secondary[i].label);
    publish(cell, secondary[i].action);
  }
}

void PomodoroActivity::renderBase() {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_POMODORO));
  renderUi();
}

void PomodoroActivity::render(RenderLock&&) {
  // A popup that replaced another (Settings -> Preset) may be smaller: repaint the screen under it first.
  if (optionPopup.isActive() && optionPopup.takeReplaced()) renderBase();
  if (optionPopup.processRender(renderer, mappedInput)) return;
  renderBase();

  const FocusSession& session = FOCUS.session();
  formatSettingLabels();
  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), primaryLabel(session), tr(STR_POMODORO_PRESET),
                            canSkip(session) ? tr(STR_POMODORO_SKIP) : (hasContextAction() ? contextLabel() : ""));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
