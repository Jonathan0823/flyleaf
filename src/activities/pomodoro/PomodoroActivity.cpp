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
#include "activities/util/IntervalSelectionActivity.h"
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
constexpr fui::ActionId ACTION_WORK_LENGTH = 4;
constexpr fui::ActionId ACTION_BREAK_LENGTH = 5;
constexpr fui::ActionId ACTION_SOUND = 6;
constexpr fui::ActionId ACTION_CONTEXT = 7;
constexpr fui::ActionId ACTION_PRESET = 8;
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
  app.on(ACTION_WORK_LENGTH, &PomodoroActivity::onActionEvent<&PomodoroActivity::editWorkLength>, this);
  app.on(ACTION_BREAK_LENGTH, &PomodoroActivity::onActionEvent<&PomodoroActivity::editBreakLength>, this);
  app.on(ACTION_PRESET, &PomodoroActivity::onActionEvent<&PomodoroActivity::editPreset>, this);
  app.on(ACTION_SOUND, &PomodoroActivity::onActionEvent<&PomodoroActivity::editSound>, this);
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
                                  const int minValue, const int maxValue, const bool work) {
  auto selector =
      makeUniqueNoThrow<IntervalSelectionActivity>(renderer, mappedInput, activityName, titleId, current, minValue,
                                                   maxValue, 1, 5, StrId::STR_POMODORO_MINUTES_VALUE);
  if (!selector) {
    LOG_ERR("POM", "OOM: length selector (%u bytes)", static_cast<unsigned>(sizeof(IntervalSelectionActivity)));
    return;
  }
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
    if (duplicate) {
      const std::string ok = tr(STR_OK_BUTTON);
      const char* okOption[] = {ok.c_str()};
      // showMessage replaces this callback and destroys its captures (`this`): it must be the last thing used.
      optionPopup.showMessage("", tr(STR_POMODORO_ALREADY_SAVED), okOption, 1, 0, [](int) {});
    }
  });
}

void PomodoroActivity::editWorkLength() {
  editLength("PomodoroWorkLength", StrId::STR_POMODORO_WORK_LENGTH, FOCUS.settings().workMinutes(),
             PomodoroSettings::kMinMinutes, PomodoroSettings::kMaxWorkMinutes, true);
}

void PomodoroActivity::editBreakLength() {
  editLength("PomodoroBreakLength", StrId::STR_POMODORO_BREAK_LENGTH, FOCUS.settings().breakMinutes(),
             PomodoroSettings::kMinMinutes, PomodoroSettings::kMaxBreakMinutes, false);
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
  if (canAdd) options[optionCount++] = tr(STR_POMODORO_PRESET_ADD);
  const int deleteRow = optionCount;
  snprintf(deleteText, sizeof(deleteText), tr(STR_POMODORO_PRESET_DELETE),
           static_cast<unsigned int>(current.workMinutes()), static_cast<unsigned int>(current.breakMinutes()));
  options[optionCount++] = deleteText;
  optionPopup.show(tr(STR_POMODORO_PRESET), options, optionCount, static_cast<int>(current.selected),
                   [this, deleteRow](int choice) {
                     const PomodoroSettings& settings = FOCUS.settings();
                     if (choice < 0) return;
                     if (choice == deleteRow) {
                       confirmDeletePreset();  // replaces this callback: last use of its captures
                       return;
                     }
                     if (choice == static_cast<int>(settings.presetCount)) {
                       // Only reachable while there is room: the Add row is hidden at the maximum.
                       if (settings.presetCount < PomodoroSettings::kMaxPresets) addPreset();
                       return;
                     }
                     if (choice > static_cast<int>(settings.presetCount)) return;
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
    const std::string ok = tr(STR_OK_BUTTON);
    const char* okOption[] = {ok.c_str()};
    optionPopup.showMessage("", tr(STR_POMODORO_KEEP_ONE), okOption, 1, 0, [](int) {});
    requestUpdate();
    return;
  }
  char title[32];
  snprintf(title, sizeof(title), tr(STR_POMODORO_PRESET_DELETE_CONFIRM),
           static_cast<unsigned int>(current.workMinutes()), static_cast<unsigned int>(current.breakMinutes()));
  const std::string cancel = tr(STR_CANCEL);
  const std::string del = tr(STR_DELETE);
  const char* options[] = {cancel.c_str(), del.c_str()};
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
  auto selector = makeUniqueNoThrow<IntervalSelectionActivity>(
      renderer, mappedInput, "PomodoroAddWork", StrId::STR_POMODORO_WORK_LENGTH, current.workMinutes(),
      PomodoroSettings::kMinMinutes, PomodoroSettings::kMaxWorkMinutes, 1, 5, StrId::STR_POMODORO_MINUTES_VALUE);
  if (!selector) {
    LOG_ERR("POM", "OOM: length selector (%u bytes)", static_cast<unsigned>(sizeof(IntervalSelectionActivity)));
    return;
  }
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
  auto selector = makeUniqueNoThrow<IntervalSelectionActivity>(
      renderer, mappedInput, "PomodoroAddBreak", StrId::STR_POMODORO_BREAK_LENGTH, current.breakMinutes(),
      PomodoroSettings::kMinMinutes, PomodoroSettings::kMaxBreakMinutes, 1, 5, StrId::STR_POMODORO_MINUTES_VALUE);
  if (!selector) {
    LOG_ERR("POM", "OOM: length selector (%u bytes)", static_cast<unsigned>(sizeof(IntervalSelectionActivity)));
    return;
  }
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
    if (added == PomodoroSettings::AddResult::Duplicate) {
      const std::string ok = tr(STR_OK_BUTTON);
      const char* okOption[] = {ok.c_str()};
      optionPopup.showMessage("", tr(STR_POMODORO_ALREADY_SAVED), okOption, 1, 0, [](int) {});
    }
  });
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

void PomodoroActivity::formatSettingLabels() {
  const PomodoroSettings& settings = FOCUS.settings();
  snprintf(presetLabel, sizeof(presetLabel), tr(STR_POMODORO_PRESET_VALUE),
           static_cast<unsigned int>(settings.workMinutes()), static_cast<unsigned int>(settings.breakMinutes()));
  snprintf(workLabel, sizeof(workLabel), "%s %d", tr(STR_POMODORO_WORK), static_cast<int>(settings.workMinutes()));
  snprintf(breakLabel, sizeof(breakLabel), "%s %d", tr(STR_POMODORO_BREAK), static_cast<int>(settings.breakMinutes()));
  if (settings.soundOn) {
    char repeats[16];
    snprintf(repeats, sizeof(repeats), tr(STR_POMODORO_SOUND_REPEATS_VALUE),
             static_cast<unsigned int>(settings.soundRepeats));
    snprintf(soundLabel, sizeof(soundLabel), "%s %s", tr(STR_POMODORO_SOUND), repeats);
  } else {
    snprintf(soundLabel, sizeof(soundLabel), "%s %s", tr(STR_POMODORO_SOUND), tr(STR_STATE_OFF));
  }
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

  // The minutes are the screen's hero: remap the title slot to the large sans.
  uiTarget.setFont(fui::GfxRendererTarget::FONT_TITLE, NOTOSANS_18_FONT_ID);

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

  const auto& theme = screen.theme();
  const fui::Rect body = screen.body();
  const int16_t bodyLine = screen.target().lineHeight(theme.bodyText.font);
  const int16_t titleLine = screen.target().lineHeight(theme.titleText.font);
  const int16_t gap = theme.spaceMd;

  phaseText[0] = '\0';
  statusText[0] = '\0';
  if (idle) {
    snprintf(phaseText, sizeof(phaseText), "%s", tr(STR_POMODORO_WORK));
  } else {
    snprintf(phaseText, sizeof(phaseText), "%s",
             session.phase() == FocusSession::Phase::Work ? tr(STR_POMODORO_WORK) : tr(STR_POMODORO_BREAK));
  }
  if (awaiting) {
    snprintf(bigText, sizeof(bigText), "%s", tr(STR_POMODORO_ENDED));
    formatClock(clockText, sizeof(clockText), session.endTime());
    snprintf(statusText, sizeof(statusText), tr(STR_POMODORO_ENDED_AT), clockText);
  } else {
    snprintf(bigText, sizeof(bigText), tr(STR_POMODORO_MINUTES_LEFT), displayMinutes());
    if (paused) {
      snprintf(statusText, sizeof(statusText), "%s", tr(STR_POMODORO_PAUSED));
    } else if (!idle) {
      formatClock(clockText, sizeof(clockText), now + session.remainingSeconds(now));
      snprintf(statusText, sizeof(statusText), tr(STR_POMODORO_ENDS_AT), clockText);
    } else if (now == 0) {
      snprintf(statusText, sizeof(statusText), "%s", tr(STR_POMODORO_NO_CLOCK));
    }
  }
  // A failed start shows the reason in any state; an open stop confirmation takes the line last.
  if (clockMissing) snprintf(statusText, sizeof(statusText), "%s", tr(STR_POMODORO_NO_CLOCK));
  if (confirmingStop) snprintf(statusText, sizeof(statusText), "%s", tr(STR_POMODORO_STOP_PROMPT));

  formatSettingLabels();
  const int16_t buttonHeight = touch ? theme.rowHeight : 0;
  // Touch: a row of settings buttons sits above the action buttons.
  const int16_t settingsRowHeight = touch ? static_cast<int16_t>(theme.rowHeight + gap) : 0;
  const bool showHoldHint = !touch && !idle;
  // Without a touch screen the side buttons edit the lengths; say so on screen.
  const bool showLengthHint = !touch;
  snprintf(lengthHintText, sizeof(lengthHintText), tr(STR_POMODORO_LENGTH_HINT), workLabel, breakLabel);
  const int16_t blockHeight =
      static_cast<int16_t>(bodyLine + gap + titleLine + gap + bodyLine + (showIntent ? gap + bodyLine : 0) +
                           (showCompleted ? gap + bodyLine : 0) + (showHoldHint ? gap + bodyLine : 0) +
                           (showLengthHint ? gap + bodyLine : 0));
  const int16_t available = static_cast<int16_t>(body.height - buttonHeight - settingsRowHeight);
  int16_t y = static_cast<int16_t>(body.y + std::max<int>(0, (available - blockHeight) / 2));

  fui::TextStyle phaseStyle = theme.bodyText;
  phaseStyle.align = fui::TextAlign::Center;
  screen.target().text(fui::Rect{body.x, y, body.width, bodyLine}, phaseText, phaseStyle);
  y = static_cast<int16_t>(y + bodyLine + gap);

  fui::TextStyle bigStyle = theme.titleText;
  bigStyle.align = fui::TextAlign::Center;
  bigStyle.bold = true;
  const fui::Rect bigRect{body.x, y, body.width, titleLine};
  screen.target().text(bigRect, bigText, bigStyle);
  if (paused) {
    // An obvious frame marks the frozen timer.
    screen.target().stroke(fui::Rect{static_cast<int16_t>(body.x + body.width / 8), static_cast<int16_t>(y - gap / 2),
                                     static_cast<int16_t>(body.width * 3 / 4), static_cast<int16_t>(titleLine + gap)},
                           fui::Paint::solid(fui::Color::Black), 3, theme.controlRadius);
  }
  y = static_cast<int16_t>(y + titleLine + gap);

  fui::TextStyle statusStyle = theme.bodyText;
  statusStyle.align = fui::TextAlign::Center;
  statusStyle.bold = paused;
  screen.target().text(fui::Rect{body.x, y, body.width, bodyLine}, statusText, statusStyle);
  y = static_cast<int16_t>(y + bodyLine + gap);

  if (showIntent) {
    fui::TextStyle intentStyle = theme.bodyText;
    intentStyle.align = fui::TextAlign::Center;
    screen.target().text(fui::Rect{body.x, y, body.width, bodyLine}, intentLineText, intentStyle);
    y = static_cast<int16_t>(y + bodyLine + gap);
  }

  if (showCompleted) {
    fui::TextStyle completedStyle = theme.bodyText;
    completedStyle.align = fui::TextAlign::Center;
    screen.target().text(fui::Rect{body.x, y, body.width, bodyLine}, completedText, completedStyle);
    y = static_cast<int16_t>(y + bodyLine + gap);
  }

  if (showHoldHint) {
    fui::TextStyle hintStyle = theme.smallText;
    hintStyle.align = fui::TextAlign::Center;
    screen.target().text(fui::Rect{body.x, y, body.width, bodyLine}, tr(STR_POMODORO_HOLD_STOP), hintStyle);
    y = static_cast<int16_t>(y + bodyLine + gap);
  }

  if (showLengthHint) {
    fui::TextStyle lengthStyle = theme.smallText;
    lengthStyle.align = fui::TextAlign::Center;
    screen.target().text(fui::Rect{body.x, y, body.width, bodyLine}, lengthHintText, lengthStyle);
  }

  if (touch) {
    const int16_t settingsY = static_cast<int16_t>(body.y + body.height - buttonHeight - settingsRowHeight);
    const int16_t settingGap = theme.spaceMd;
    const char* const settingLabels[] = {presetLabel, workLabel, breakLabel, soundLabel};
    const fui::ActionId settingActions[] = {ACTION_PRESET, ACTION_WORK_LENGTH, ACTION_BREAK_LENGTH, ACTION_SOUND};
    constexpr int settingCount = static_cast<int>(sizeof(settingLabels) / sizeof(settingLabels[0]));
    static_assert(sizeof(settingActions) / sizeof(settingActions[0]) == settingCount, "one action per setting label");
    const int16_t settingWidth = static_cast<int16_t>((body.width - settingGap * (settingCount - 1)) / settingCount);
    for (int i = 0; i < settingCount; i++) {
      fui::ButtonProps setting;
      setting.label = settingLabels[i];
      setting.action = settingActions[i];
      setting.inputMask = fui::InputTouch;
      setting.text = theme.smallText;
      fui::button(screen.frame(),
                  fui::Rect{static_cast<int16_t>(body.x + i * (settingWidth + settingGap)), settingsY, settingWidth,
                            buttonHeight},
                  setting);
    }

    const int16_t buttonGap = theme.spaceMd;
    const int buttonCount = (idle ? 1 : (skippable ? 3 : 2)) + (contextual ? 1 : 0);
    const int16_t buttonWidth = static_cast<int16_t>((body.width - buttonGap * (buttonCount - 1)) / buttonCount);
    const int16_t buttonY = static_cast<int16_t>(body.y + body.height - buttonHeight);

    fui::ButtonProps primary;
    primary.label = primaryLabel(session);
    primary.action = ACTION_PRIMARY;
    primary.inputMask = fui::InputTouch;
    primary.text = theme.bodyText;
    fui::button(screen.frame(), fui::Rect{body.x, buttonY, buttonWidth, buttonHeight}, primary);
    int16_t nextX = static_cast<int16_t>(body.x + buttonWidth + buttonGap);

    if (contextual) {
      fui::ButtonProps context;
      context.label = contextLabel();
      context.action = ACTION_CONTEXT;
      context.inputMask = fui::InputTouch;
      context.text = theme.bodyText;
      fui::button(screen.frame(), fui::Rect{nextX, buttonY, buttonWidth, buttonHeight}, context);
      nextX = static_cast<int16_t>(nextX + buttonWidth + buttonGap);
    }

    if (skippable) {
      fui::ButtonProps skip;
      skip.label = tr(STR_POMODORO_SKIP);
      skip.action = ACTION_SKIP;
      skip.inputMask = fui::InputTouch;
      skip.text = theme.bodyText;
      fui::button(screen.frame(), fui::Rect{nextX, buttonY, buttonWidth, buttonHeight}, skip);
      nextX = static_cast<int16_t>(nextX + buttonWidth + buttonGap);
    }

    if (!idle) {
      fui::ButtonProps stop;
      stop.label = confirmingStop ? tr(STR_POMODORO_STOP_CONFIRM) : tr(STR_POMODORO_STOP);
      stop.action = ACTION_SECONDARY;
      stop.inputMask = fui::InputTouch;
      stop.text = theme.bodyText;
      fui::button(screen.frame(), fui::Rect{nextX, buttonY, buttonWidth, buttonHeight}, stop);
    }
  }
}

void PomodoroActivity::render(RenderLock&&) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_POMODORO));
  renderUi();

  const FocusSession& session = FOCUS.session();
  formatSettingLabels();
  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), primaryLabel(session), tr(STR_POMODORO_PRESET),
                            canSkip(session) ? tr(STR_POMODORO_SKIP) : (hasContextAction() ? contextLabel() : ""));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
