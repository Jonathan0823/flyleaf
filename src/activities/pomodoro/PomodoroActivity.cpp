#include "PomodoroActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <memory>
#include <variant>

#include "CrossPointSettings.h"
#include "activities/util/IntervalSelectionActivity.h"
#include "components/UITheme.h"
#include "focus/FocusService.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_PRIMARY = 1;
constexpr fui::ActionId ACTION_SECONDARY = 2;
constexpr fui::ActionId ACTION_SKIP = 3;
constexpr fui::ActionId ACTION_WORK_LENGTH = 4;
constexpr fui::ActionId ACTION_BREAK_LENGTH = 5;
constexpr fui::ActionId ACTION_SOUND = 6;
constexpr unsigned long STOP_HOLD_MS = 800;

void formatClock(char* buf, const size_t size, const int64_t epoch) {
  const time_t t = static_cast<time_t>(epoch);
  struct tm local;
  localtime_r(&t, &local);
  if (SETTINGS.clockFormat == 1) {
    int hour12 = local.tm_hour % 12;
    if (hour12 == 0) hour12 = 12;
    snprintf(buf, size, "%d:%02d %s", hour12, local.tm_min, local.tm_hour >= 12 ? "PM" : "AM");
  } else {
    snprintf(buf, size, "%02d:%02d", local.tm_hour, local.tm_min);
  }
}
}  // namespace

PomodoroActivity::PomodoroActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Pomodoro", renderer, mappedInput), UiAppHost(renderer) {}

void PomodoroActivity::onEnter() {
  Activity::onEnter();
  confirmingStop = false;
  lastRevision = FOCUS.revision();
  lastMinutes = displayMinutes();
  resetUi();
  app.on(ACTION_PRIMARY, &PomodoroActivity::onPrimaryEvent, this);
  app.on(ACTION_SECONDARY, &PomodoroActivity::onSecondaryEvent, this);
  app.on(ACTION_SKIP, &PomodoroActivity::onSkipEvent, this);
  app.on(ACTION_WORK_LENGTH, &PomodoroActivity::onWorkLengthEvent, this);
  app.on(ACTION_BREAK_LENGTH, &PomodoroActivity::onBreakLengthEvent, this);
  app.on(ACTION_SOUND, &PomodoroActivity::onSoundEvent, this);
  app.setScreen(&PomodoroActivity::screenTrampoline, this);
  requestUpdate();
}

int PomodoroActivity::displayMinutes() const {
  const FocusSession& session = FOCUS.session();
  if (session.phase() == FocusSession::Phase::Idle) return session.workMinutes();
  return static_cast<int>((session.remainingSeconds(FOCUS.now()) + 59) / 60);
}

void PomodoroActivity::primaryAction() {
  if (confirmingStop) {
    confirmingStop = false;
    requestUpdate();
    return;
  }
  const FocusSession& session = FOCUS.session();
  if (session.phase() == FocusSession::Phase::Idle) {
    FOCUS.startWork();
  } else if (session.status() == FocusSession::Status::Running) {
    FOCUS.pause();
  } else if (session.status() == FocusSession::Status::Paused) {
    FOCUS.resume();
  } else {
    FOCUS.startNext();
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
  const FocusSession& session = FOCUS.session();
  if (session.phase() == FocusSession::Phase::Idle || session.status() == FocusSession::Status::AwaitingNext) return;
  confirmingStop = false;
  FOCUS.skip();
  requestUpdate();
}

void PomodoroActivity::editLength(const char* const activityName, const StrId titleId, const int current,
                                  const int minValue, const int maxValue, const bool work) {
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(renderer, mappedInput, activityName, titleId, current, minValue,
                                                  maxValue, 1, 5, StrId::STR_POMODORO_MINUTES_VALUE),
      [this, work](const ActivityResult& result) {
        if (!result.isCancelled) {
          PomodoroSettings next = FOCUS.settings();
          const uint32_t minutes = std::get<IntervalResult>(result.data).value;
          if (work) {
            next.workMinutes = PomodoroSettings::clampWork(minutes);
          } else {
            next.breakMinutes = PomodoroSettings::clampBreak(minutes);
          }
          FOCUS.updateSettings(next);
        }
        lastRevision = FOCUS.revision();
        lastMinutes = displayMinutes();
        requestUpdate();
      });
}

void PomodoroActivity::editWorkLength() {
  editLength("PomodoroWorkLength", StrId::STR_POMODORO_WORK_LENGTH, FOCUS.settings().workMinutes,
             PomodoroSettings::kMinMinutes, PomodoroSettings::kMaxWorkMinutes, true);
}

void PomodoroActivity::editBreakLength() {
  editLength("PomodoroBreakLength", StrId::STR_POMODORO_BREAK_LENGTH, FOCUS.settings().breakMinutes,
             PomodoroSettings::kMinMinutes, PomodoroSettings::kMaxBreakMinutes, false);
}

void PomodoroActivity::toggleSound() {
  PomodoroSettings next = FOCUS.settings();
  next.soundOn = !next.soundOn;
  FOCUS.updateSettings(next);
  requestUpdate();
}

void PomodoroActivity::formatSettingLabels() {
  const PomodoroSettings& settings = FOCUS.settings();
  snprintf(workLabel, sizeof(workLabel), "%s %d", tr(STR_POMODORO_WORK), static_cast<int>(settings.workMinutes));
  snprintf(breakLabel, sizeof(breakLabel), "%s %d", tr(STR_POMODORO_BREAK), static_cast<int>(settings.breakMinutes));
  snprintf(soundLabel, sizeof(soundLabel), "%s: %s", tr(STR_POMODORO_SOUND),
           settings.soundOn ? tr(STR_STATE_ON) : tr(STR_STATE_OFF));
}

void PomodoroActivity::onWorkLengthEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<PomodoroActivity*>(user);
  self->app.clearTapFlash();
  self->editWorkLength();
}

void PomodoroActivity::onBreakLengthEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<PomodoroActivity*>(user);
  self->app.clearTapFlash();
  self->editBreakLength();
}

void PomodoroActivity::onSoundEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<PomodoroActivity*>(user);
  self->app.clearTapFlash();
  self->toggleSound();
}

void PomodoroActivity::onSkipEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<PomodoroActivity*>(user);
  self->app.clearTapFlash();
  self->skipAction();
}

void PomodoroActivity::onPrimaryEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<PomodoroActivity*>(user);
  self->app.clearTapFlash();
  self->primaryAction();
}

void PomodoroActivity::onSecondaryEvent(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<PomodoroActivity*>(user);
  self->app.clearTapFlash();
  self->secondaryAction();
}

void PomodoroActivity::loop() {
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
    skipAction();
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    toggleSound();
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
  const bool canSkip = !idle && !awaiting;
  const bool showCompleted = !idle;
  char completedText[32];
  snprintf(completedText, sizeof(completedText), tr(STR_POMODORO_COMPLETED), static_cast<int>(session.completedWork()));

  const auto& theme = screen.theme();
  const fui::Rect body = screen.body();
  const int16_t bodyLine = screen.target().lineHeight(theme.bodyText.font);
  const int16_t titleLine = screen.target().lineHeight(theme.titleText.font);
  const int16_t gap = theme.spaceMd;

  char phaseText[32];
  char bigText[48];
  char statusText[48];
  char clockText[16];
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

  formatSettingLabels();
  const int16_t buttonHeight = touch ? theme.rowHeight : 0;
  // Touch: a row of settings buttons sits above the action buttons.
  const int16_t settingsRowHeight = touch ? static_cast<int16_t>(theme.rowHeight + gap) : 0;
  const bool showHoldHint = !touch && !idle;
  const int16_t blockHeight =
      static_cast<int16_t>(bodyLine + gap + titleLine + gap + bodyLine + (showCompleted ? gap + bodyLine : 0) +
                           (showHoldHint ? gap + bodyLine : 0));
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
  }

  if (touch) {
    const int16_t settingsY = static_cast<int16_t>(body.y + body.height - buttonHeight - settingsRowHeight);
    const int16_t settingGap = theme.spaceMd;
    const int16_t settingWidth = static_cast<int16_t>((body.width - settingGap * 2) / 3);
    const char* const settingLabels[3] = {workLabel, breakLabel, soundLabel};
    const fui::ActionId settingActions[3] = {ACTION_WORK_LENGTH, ACTION_BREAK_LENGTH, ACTION_SOUND};
    for (int i = 0; i < 3; i++) {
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
    const int buttonCount = idle ? 1 : (canSkip ? 3 : 2);
    const int16_t buttonWidth = static_cast<int16_t>((body.width - buttonGap * (buttonCount - 1)) / buttonCount);
    const int16_t buttonY = static_cast<int16_t>(body.y + body.height - buttonHeight);

    const char* primaryLabel;
    if (confirmingStop) {
      primaryLabel = tr(STR_CANCEL);
    } else if (idle) {
      primaryLabel = tr(STR_POMODORO_START);
    } else if (paused) {
      primaryLabel = tr(STR_POMODORO_RESUME);
    } else if (awaiting) {
      primaryLabel =
          session.phase() == FocusSession::Phase::Work ? tr(STR_POMODORO_START_BREAK) : tr(STR_POMODORO_START_WORK);
    } else {
      primaryLabel = tr(STR_POMODORO_PAUSE);
    }

    fui::ButtonProps primary;
    primary.label = primaryLabel;
    primary.action = ACTION_PRIMARY;
    primary.inputMask = fui::InputTouch;
    primary.text = theme.bodyText;
    fui::button(screen.frame(), fui::Rect{body.x, buttonY, idle ? body.width : buttonWidth, buttonHeight}, primary);
    int16_t nextX = static_cast<int16_t>(body.x + buttonWidth + buttonGap);

    if (canSkip) {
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
      stop.label = tr(STR_POMODORO_STOP);
      stop.action = ACTION_SECONDARY;
      stop.inputMask = fui::InputTouch;
      stop.text = theme.bodyText;
      fui::button(screen.frame(), fui::Rect{nextX, buttonY, buttonWidth, buttonHeight}, stop);
    }
  }
}

void PomodoroActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 tr(STR_POMODORO));
  renderUi();

  const FocusSession& session = FOCUS.session();
  const char* confirmLabel = tr(STR_POMODORO_START);
  if (session.phase() != FocusSession::Phase::Idle) {
    if (confirmingStop) {
      confirmLabel = tr(STR_CANCEL);
    } else if (session.status() == FocusSession::Status::Running) {
      confirmLabel = tr(STR_POMODORO_PAUSE);
    } else if (session.status() == FocusSession::Status::Paused) {
      confirmLabel = tr(STR_POMODORO_RESUME);
    } else {
      confirmLabel =
          session.phase() == FocusSession::Phase::Work ? tr(STR_POMODORO_START_BREAK) : tr(STR_POMODORO_START_WORK);
    }
  }
  formatSettingLabels();
  const auto labels = mappedInput.mapLabels(
      tr(STR_BACK), confirmLabel, soundLabel,
      session.phase() != FocusSession::Phase::Idle && session.status() != FocusSession::Status::AwaitingNext
          ? tr(STR_POMODORO_SKIP)
          : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
