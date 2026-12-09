#include <gtest/gtest.h>

#include <vector>

#include "home/HomeModel.h"

using namespace homemodel;

namespace {

std::vector<Tile> tilesOf(const HomeModel& m) {
  std::vector<Tile> out;
  for (int i = 0; i < m.tileCount; ++i) out.push_back(m.tiles[i].tile);
  return out;
}

Inputs withBook() {
  Inputs in;
  in.book.present = true;
  in.book.title = "Dune";
  in.book.author = "Frank Herbert";
  in.book.progressPercent = 42;
  return in;
}

Inputs withTime(int hour, int minute, bool use12h = false) {
  Inputs in;
  in.time.known = true;
  in.time.hour = hour;
  in.time.minute = minute;
  in.time.use12h = use12h;
  return in;
}

Inputs withFocus(FocusSession::Phase phase, FocusSession::Status status, int64_t remaining) {
  Inputs in;
  in.focus.phase = phase;
  in.focus.status = status;
  in.focus.remainingSeconds = remaining;
  return in;
}

}  // namespace

// ---- tiles ----

TEST(HomeModelTest, TilesAreLibraryFilesConnectTodayExpensesSettings) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_EQ(tilesOf(m), (std::vector<Tile>{Tile::Library, Tile::Files, Tile::Connect, Tile::Tasks, Tile::Expenses,
                                           Tile::Settings}));
  EXPECT_LE(m.tileCount, HomeModel::kMaxTiles);
}

TEST(HomeModelTest, ExpensesTileIsEnabledAndOpensTheExpensesScreen) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_EQ(m.tiles[4].tile, Tile::Expenses);
  EXPECT_EQ(m.tiles[4].action, Action::Expenses);
  EXPECT_TRUE(m.tiles[4].enabled);
  EXPECT_NE(m.focusIndexOf(Action::Expenses), -1);
}

TEST(HomeModelDeskTest, HasNoExpensesTileButExpensesIsAButtonStopBeforeTheHomeIcon) {
  const auto m = buildDesk(Inputs{});
  EXPECT_EQ(m.tileCount, 0);
  EXPECT_EQ(m.focusIndexOf(Action::Expenses), m.focusCount - 2);
  EXPECT_EQ(m.focusAt(m.focusCount - 1), Action::ToggleMode);
}

TEST(HomeModelTest, TodayTileIsEnabledAndOpensTheTodayScreen) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_EQ(m.tiles[3].tile, Tile::Tasks);
  EXPECT_EQ(m.tiles[3].action, Action::Tasks);
  EXPECT_TRUE(m.tiles[3].enabled);
}

TEST(HomeModelTest, PluginsAndOpdsAreNoLongerTiles) {
  // They are reached from the Library screen: whatever is configured, the grid is the same.
  const auto m = buildHandheld(Inputs{});
  for (int i = 0; i < m.tileCount; ++i) {
    EXPECT_NE(m.tiles[i].action, Action::None) << i;
  }
}

TEST(HomeModelTest, ModeIconFollowsTheRequestedMode) {
  Inputs in;
  in.requestedMode = DeviceModeKind::Handheld;
  EXPECT_EQ(buildHandheld(in).modeToggle, Tile::DeskMode);
  in.requestedMode = DeviceModeKind::Desk;
  EXPECT_EQ(buildHandheld(in).modeToggle, Tile::HandheldMode);
}

TEST(HomeModelTest, ModeToggleIsNotATileButTheLastButtonStop) {
  const auto m = buildHandheld(Inputs{});
  for (int i = 0; i < m.tileCount; ++i) {
    EXPECT_NE(m.tiles[i].action, Action::ToggleMode) << i;
  }
  EXPECT_EQ(m.focusIndexOf(Action::ToggleMode), m.focusCount - 1);
}

TEST(HomeModelTest, TileActionsMatchTheirTiles) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_EQ(m.tiles[0].action, Action::Library);
  EXPECT_EQ(m.tiles[1].action, Action::Files);
  EXPECT_EQ(m.tiles[2].action, Action::Connect);
  EXPECT_EQ(m.tiles[3].action, Action::Tasks);
  EXPECT_EQ(m.tiles[4].action, Action::Expenses);
  EXPECT_EQ(m.tiles[5].action, Action::Settings);
}

// ---- book card ----

TEST(HomeModelTest, NoCurrentBookGivesAChooseBookCardThatOpensTheLibrary) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_FALSE(m.book.present);
  EXPECT_EQ(m.book.action, Action::ChooseBook);
  EXPECT_TRUE(m.book.title.empty());
  EXPECT_EQ(m.book.progressPercent, -1);
}

TEST(HomeModelTest, CurrentBookCardCarriesTitleAuthorAndProgress) {
  const auto m = buildHandheld(withBook());
  EXPECT_TRUE(m.book.present);
  EXPECT_EQ(m.book.action, Action::OpenBook);
  EXPECT_EQ(m.book.title, "Dune");
  EXPECT_EQ(m.book.author, "Frank Herbert");
  EXPECT_EQ(m.book.progressPercent, 42);
}

TEST(HomeModelTest, UnknownProgressHasNoBarAndHugeProgressClamps) {
  auto in = withBook();
  in.book.progressPercent = -1;
  EXPECT_EQ(buildHandheld(in).book.progressPercent, -1);
  in.book.progressPercent = 250;
  EXPECT_EQ(buildHandheld(in).book.progressPercent, 100);
}

TEST(HomeModelTest, BookDetailsAreIgnoredWithoutABook) {
  Inputs in;
  in.book.title = "Stale";
  in.book.present = false;
  EXPECT_TRUE(buildHandheld(in).book.title.empty());
}

// ---- focus order (button navigation) ----

TEST(HomeModelTest, FocusOrderIsBookPomodoroBarPomodoroButtonTilesThenModeIcon) {
  const auto m = buildHandheld(withBook());
  ASSERT_EQ(m.focusCount, 10);
  EXPECT_EQ(m.focusAt(0), Action::OpenBook);
  EXPECT_EQ(m.focusAt(1), Action::PomodoroOpen);
  EXPECT_EQ(m.focusAt(2), Action::PomodoroPrimary);
  EXPECT_EQ(m.focusAt(3), Action::Library);
  EXPECT_EQ(m.focusAt(6), Action::Tasks);
  EXPECT_EQ(m.focusAt(7), Action::Expenses);
  EXPECT_EQ(m.focusAt(8), Action::Settings);
  EXPECT_EQ(m.focusAt(9), Action::ToggleMode);
  EXPECT_EQ(m.focusAt(10), Action::None);
  EXPECT_EQ(m.focusAt(-1), Action::None);
}

TEST(HomeModelTest, ConfirmOnTheDefaultSelectionResumesReadingInOneAction) {
  EXPECT_EQ(buildHandheld(withBook()).focusAt(0), Action::OpenBook);
  EXPECT_EQ(buildHandheld(Inputs{}).focusAt(0), Action::ChooseBook);
}

TEST(HomeModelTest, FocusIndexOfFindsStopsAndMissesAbsentOnes) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_EQ(m.focusIndexOf(Action::ToggleMode), 9);
  EXPECT_EQ(m.focusIndexOf(Action::Settings), 8);
  EXPECT_EQ(m.focusIndexOf(Action::Expenses), 7);
  EXPECT_EQ(m.focusIndexOf(Action::Tasks), 6);
  EXPECT_EQ(m.focusIndexOf(Action::TickTask1), -1);
  EXPECT_EQ(m.focusIndexOf(Action::PomodoroOpen), 1);
  EXPECT_EQ(m.focusIndexOf(Action::PomodoroPrimary), 2);
}

// ---- clock, date, battery ----

TEST(HomeModelTest, TwentyFourHourClock) {
  const auto m = buildHandheld(withTime(9, 5));
  EXPECT_TRUE(m.clock.known);
  EXPECT_STREQ(m.clock.digits, "09:05");
  EXPECT_STREQ(m.clock.suffix, "");
  EXPECT_EQ(m.clock.minuteOfDay, 545);
}

TEST(HomeModelTest, TwelveHourClockDropsLeadingZeroAndAddsSuffix) {
  auto m = buildHandheld(withTime(9, 5, true));
  EXPECT_STREQ(m.clock.digits, "9:05");
  EXPECT_STREQ(m.clock.suffix, "AM");
  m = buildHandheld(withTime(0, 0, true));
  EXPECT_STREQ(m.clock.digits, "12:00");
  EXPECT_STREQ(m.clock.suffix, "AM");
  m = buildHandheld(withTime(12, 30, true));
  EXPECT_STREQ(m.clock.digits, "12:30");
  EXPECT_STREQ(m.clock.suffix, "PM");
  m = buildHandheld(withTime(23, 59, true));
  EXPECT_STREQ(m.clock.digits, "11:59");
  EXPECT_STREQ(m.clock.suffix, "PM");
}

TEST(HomeModelTest, UnsetClockShowsPlaceholderAndNoDate) {
  const auto m = buildHandheld(Inputs{});
  EXPECT_FALSE(m.clock.known);
  EXPECT_STREQ(m.clock.digits, "--:--");
  EXPECT_EQ(m.clock.weekday, -1);
  EXPECT_EQ(m.clock.month, 0);
}

TEST(HomeModelTest, DateFieldsPassThrough) {
  auto in = withTime(10, 42);
  in.time.weekday = 6;  // Saturday
  in.time.month = 12;
  in.time.day = 5;
  const auto m = buildHandheld(in);
  EXPECT_EQ(m.clock.weekday, 6);
  EXPECT_EQ(m.clock.month, 12);
  EXPECT_EQ(m.clock.day, 5);
}

TEST(HomeModelTest, OutOfRangeTimeIsClampedNotFormattedWild) {
  auto in = withTime(99, -5);
  const auto m = buildHandheld(in);
  EXPECT_STREQ(m.clock.digits, "23:00");
}

TEST(HomeModelTest, BatteryKnownOnlyWhenReported) {
  Inputs in;
  EXPECT_FALSE(buildHandheld(in).battery.known);
  in.batteryPercent = 72;
  const auto m = buildHandheld(in);
  EXPECT_TRUE(m.battery.known);
  EXPECT_EQ(m.battery.percent, 72);
  in.batteryPercent = 140;
  EXPECT_EQ(buildHandheld(in).battery.percent, 100);
}

TEST(HomeModelTest, ChargingFollowsInputOnBothForms) {
  Inputs in;
  in.batteryPercent = 50;
  EXPECT_FALSE(buildHandheld(in).battery.charging);
  in.charging = true;
  EXPECT_TRUE(buildHandheld(in).battery.charging);
  EXPECT_TRUE(buildDesk(in).battery.charging);
}

// ---- Pomodoro bar ----

TEST(HomeModelTest, IdlePomodoroIsReadyWithTheWorkLength) {
  Inputs in;
  in.focus.workMinutes = 25;
  const auto m = buildHandheld(in);
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::Ready);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Start);
  EXPECT_EQ(m.pomodoro.minutes, 25);
  EXPECT_FALSE(m.pomodoro.inverted);
  EXPECT_EQ(m.pomodoro.progressPermille, -1);
  EXPECT_FALSE(m.pomodoro.clockMissing);
}

TEST(HomeModelTest, IdlePomodoroWithoutAClockSaysSo) {
  Inputs in;
  in.focus.clockSet = false;
  EXPECT_TRUE(buildHandheld(in).pomodoro.clockMissing);
}

TEST(HomeModelTest, RunningWorkIsInvertedWithMinutesLeftRoundedUpAndProgress) {
  // 18:42 left of 25:00 -> 19 min, 25% elapsed
  const auto m = buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 18 * 60 + 42));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::Working);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Pause);
  EXPECT_TRUE(m.pomodoro.inverted);
  EXPECT_EQ(m.pomodoro.minutes, 19);
  EXPECT_EQ(m.pomodoro.progressPermille, 252);
}

TEST(HomeModelTest, ProgressUsesTheActivePhaseLengthNotTheConfiguredOne) {
  auto in = withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 10 * 60);
  in.focus.workMinutes = 50;
  in.focus.phaseSeconds = 25 * 60;
  EXPECT_EQ(buildHandheld(in).pomodoro.progressPermille, 600);
}

TEST(HomeModelTest, PausedWorkOffersResumeAndIsNotInverted) {
  const auto m = buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::Paused, 600));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::WorkPaused);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Resume);
  EXPECT_FALSE(m.pomodoro.inverted);
  EXPECT_EQ(m.pomodoro.minutes, 10);
}

TEST(HomeModelTest, BreakUsesTheBreakLengthForProgress) {
  auto in = withFocus(FocusSession::Phase::Break, FocusSession::Status::Running, 150);
  in.focus.breakMinutes = 5;
  const auto m = buildHandheld(in);
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::Break);
  EXPECT_EQ(m.pomodoro.progressPermille, 500);
  EXPECT_EQ(m.pomodoro.minutes, 3);
}

TEST(HomeModelTest, PausedBreakOffersResume) {
  const auto m = buildHandheld(withFocus(FocusSession::Phase::Break, FocusSession::Status::Paused, 120));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::BreakPaused);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Resume);
}

TEST(HomeModelTest, EndedPhasesOfferTheNextOne) {
  auto m = buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::AwaitingNext, 0));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::WorkEnded);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::StartBreak);
  EXPECT_EQ(m.pomodoro.progressPermille, -1);
  m = buildHandheld(withFocus(FocusSession::Phase::Break, FocusSession::Status::AwaitingNext, 0));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::BreakEnded);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::StartWork);
}

TEST(HomeModelTest, ProgressStaysInRangeWhenRemainingExceedsTheLength) {
  // A phase that began under a longer setting keeps counting down from more than today's length.
  const auto m = buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 99 * 60));
  EXPECT_EQ(m.pomodoro.progressPermille, 0);
}

TEST(HomeModelTest, AFewSecondsLeftStillShowsOneMinute) {
  const auto m = buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 5));
  EXPECT_EQ(m.pomodoro.minutes, 1);
}

// ---- Pomodoro end time ----

TEST(HomeModelTest, RunningPhasesCarryTheEndTime) {
  auto work = withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 19 * 60);
  work.focus.endEpoch = 1700000000;
  EXPECT_EQ(buildHandheld(work).pomodoro.endEpoch, 1700000000);
  EXPECT_EQ(buildDesk(work).pomodoro.endEpoch, 1700000000);
  auto brk = withFocus(FocusSession::Phase::Break, FocusSession::Status::Running, 150);
  brk.focus.endEpoch = 1700000150;
  EXPECT_EQ(buildHandheld(brk).pomodoro.endEpoch, 1700000150);
}

TEST(HomeModelTest, NoEndTimeUnlessAPhaseIsRunning) {
  using P = FocusSession::Phase;
  using S = FocusSession::Status;
  struct Case {
    P phase;
    S status;
  };
  const Case cases[] = {{P::Idle, S::AwaitingNext},
                        {P::Work, S::Paused},
                        {P::Break, S::Paused},
                        {P::Work, S::AwaitingNext},
                        {P::Break, S::AwaitingNext}};
  for (const Case& c : cases) {
    auto in = withFocus(c.phase, c.status, 600);
    in.focus.endEpoch = 1700000000;  // a stale end time must not leak into a state that has none
    EXPECT_EQ(buildHandheld(in).pomodoro.endEpoch, 0);
    EXPECT_EQ(buildDesk(in).pomodoro.endEpoch, 0);
  }
}

TEST(HomeModelTest, RunningPhaseWithoutAClockOmitsTheEndTime) {
  auto in = withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 600);
  in.focus.endEpoch = 1700000000;
  in.focus.clockSet = false;
  EXPECT_EQ(buildHandheld(in).pomodoro.endEpoch, 0);
  in.focus.clockSet = true;
  in.focus.endEpoch = 0;
  EXPECT_EQ(buildHandheld(in).pomodoro.endEpoch, 0);
}

TEST(HomeModelTest, CommandForMatchesTheBar) {
  using P = FocusSession::Phase;
  using S = FocusSession::Status;
  EXPECT_EQ(pomodoroCommandFor(P::Idle, S::AwaitingNext), PomodoroCommand::Start);
  EXPECT_EQ(pomodoroCommandFor(P::Work, S::Running), PomodoroCommand::Pause);
  EXPECT_EQ(pomodoroCommandFor(P::Break, S::Paused), PomodoroCommand::Resume);
  EXPECT_EQ(pomodoroCommandFor(P::Work, S::AwaitingNext), PomodoroCommand::StartBreak);
  EXPECT_EQ(pomodoroCommandFor(P::Break, S::AwaitingNext), PomodoroCommand::StartWork);
}

// ---- redraw trigger ----

TEST(HomeModelTest, ContentKeyIsStableWithinAMinuteAndChangesAtTheNext) {
  auto a = withTime(10, 42);
  const auto k = buildHandheld(a).contentKey();
  EXPECT_EQ(buildHandheld(a).contentKey(), k);
  EXPECT_NE(buildHandheld(withTime(10, 43)).contentKey(), k);
}

TEST(HomeModelTest, ContentKeyIgnoresBatteryAndSeconds) {
  auto a = withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 18 * 60 + 42);
  a.batteryPercent = 70;
  auto b = a;
  b.batteryPercent = 69;
  b.focus.remainingSeconds = 18 * 60 + 1;  // same displayed minute (19)
  EXPECT_EQ(buildHandheld(a).contentKey(), buildHandheld(b).contentKey());
}

TEST(HomeModelTest, ContentKeyChangesWithPomodoroState) {
  const auto idle = buildHandheld(Inputs{}).contentKey();
  const auto running =
      buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 600)).contentKey();
  const auto paused =
      buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::Paused, 600)).contentKey();
  EXPECT_NE(idle, running);
  EXPECT_NE(running, paused);
  const auto later =
      buildHandheld(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 540)).contentKey();
  EXPECT_NE(running, later);
}

// ---- desk Home (M2, #52) ----

TEST(HomeModelDeskTest, HasNoTiles) { EXPECT_EQ(buildDesk(Inputs{}).tileCount, 0); }

// ---- desk Today block (#58) ----

namespace {
Inputs withTasks(int count) {
  Inputs in = withBook();
  static constexpr const char* kTitles[] = {"Email the landlord", "Write chapter summary"};
  static constexpr const char* kDue[] = {"Fri 4 Dec", "Sun 6 Dec"};
  in.todayTaskCount = count;
  for (int i = 0; i < count && i < static_cast<int>(in.todayTasks.size()); ++i) {
    in.todayTasks[i].title = kTitles[i];
    in.todayTasks[i].due = kDue[i];
    in.todayTasks[i].overdue = i == 0;
  }
  return in;
}
}  // namespace

TEST(HomeModelDeskTest, NoTasksKeepsTheBookAndItsFocusStop) {
  const auto m = buildDesk(withTasks(0));
  EXPECT_EQ(m.deskTaskCount, 0);
  ASSERT_EQ(m.focusCount, 4);
  EXPECT_EQ(m.focusAt(1), Action::OpenBook);
}

TEST(HomeModelDeskTest, OneTaskReplacesTheBookWithItsCheckboxAndTheTodayBlock) {
  const auto m = buildDesk(withTasks(1));
  ASSERT_EQ(m.deskTaskCount, 1);
  EXPECT_EQ(m.deskTasks[0].title, "Email the landlord");
  EXPECT_EQ(m.deskTasks[0].due, "Fri 4 Dec");
  EXPECT_TRUE(m.deskTasks[0].overdue);
  EXPECT_EQ(m.deskTasks[0].tick, Action::TickTask1);
  ASSERT_EQ(m.focusCount, 5);
  EXPECT_EQ(m.focusAt(0), Action::PomodoroPrimary);
  EXPECT_EQ(m.focusAt(1), Action::TickTask1);
  EXPECT_EQ(m.focusAt(2), Action::Tasks);
  EXPECT_EQ(m.focusAt(3), Action::Expenses);
  EXPECT_EQ(m.focusAt(4), Action::ToggleMode);
  EXPECT_EQ(m.focusIndexOf(Action::OpenBook), -1);
}

TEST(HomeModelDeskTest, TwoTasksIsTheMostTheBlockShows) {
  Inputs in = withTasks(2);
  in.todayTaskCount = 5;  // Today has more: only two fit
  const auto m = buildDesk(in);
  ASSERT_EQ(m.deskTaskCount, 2);
  EXPECT_EQ(m.deskTasks[1].title, "Write chapter summary");
  EXPECT_EQ(m.deskTasks[1].tick, Action::TickTask2);
  ASSERT_EQ(m.focusCount, 6);
  EXPECT_EQ(m.focusAt(1), Action::TickTask1);
  EXPECT_EQ(m.focusAt(2), Action::TickTask2);
  EXPECT_EQ(m.focusAt(3), Action::Tasks);
}

TEST(HomeModelDeskTest, TasksDoNotChangeTheBookView) {
  const auto m = buildDesk(withTasks(2));
  EXPECT_TRUE(m.book.present);
  EXPECT_EQ(m.book.title, "Dune");
}

TEST(HomeModelDeskTest, HandheldIgnoresTodayTasks) {
  const auto m = buildHandheld(withTasks(2));
  EXPECT_EQ(m.deskTaskCount, 0);
  EXPECT_EQ(m.focusAt(0), Action::OpenBook);
}

TEST(HomeModelDeskTest, ContentKeyChangesWhenTheTaskCountDoes) {
  EXPECT_NE(buildDesk(withTasks(0)).contentKey(), buildDesk(withTasks(1)).contentKey());
  EXPECT_NE(buildDesk(withTasks(1)).contentKey(), buildDesk(withTasks(2)).contentKey());
}

TEST(HomeModelDeskTest, FocusOrderIsPomodoroCommandThenBookThenExpensesThenHomeIcon) {
  const auto m = buildDesk(Inputs{});
  ASSERT_EQ(m.focusCount, 4);
  EXPECT_EQ(m.focusAt(0), Action::PomodoroPrimary);
  EXPECT_EQ(m.focusAt(1), Action::ChooseBook);
  EXPECT_EQ(m.focusAt(2), Action::Expenses);
  EXPECT_EQ(m.focusAt(3), Action::ToggleMode);
  EXPECT_EQ(m.focusIndexOf(Action::PomodoroOpen), -1);  // touch only: the Pomodoro block
  EXPECT_EQ(m.focusIndexOf(Action::None), -1);
}

TEST(HomeModelDeskTest, EndedPhaseCarriesTheNextPhasesLength) {
  Inputs work = withFocus(FocusSession::Phase::Work, FocusSession::Status::AwaitingNext, 0);
  work.focus.workMinutes = 30;
  work.focus.breakMinutes = 7;
  EXPECT_EQ(buildDesk(work).pomodoro.minutes, 7);
  Inputs rest = work;
  rest.focus.phase = FocusSession::Phase::Break;
  EXPECT_EQ(buildDesk(rest).pomodoro.minutes, 30);
}

TEST(HomeModelDeskTest, ClockCarriesTheYearForTheDate) {
  Inputs in = withTime(21, 56);
  in.time.year = 2026;
  EXPECT_EQ(buildDesk(in).clock.year, 2026);
  EXPECT_EQ(buildDesk(Inputs{}).clock.year, 0);
}

TEST(HomeModelDeskTest, ReadingCardPresentWithABookAndConfirmResumesIt) {
  const auto m = buildDesk(withBook());
  EXPECT_TRUE(m.book.present);
  EXPECT_EQ(m.book.title, "Dune");
  EXPECT_EQ(m.book.progressPercent, 42);
  EXPECT_EQ(m.focusAt(1), Action::OpenBook);
}

TEST(HomeModelDeskTest, ReadingCardAbsentWithoutABookOffersTheLibrary) {
  const auto m = buildDesk(Inputs{});
  EXPECT_FALSE(m.book.present);
  EXPECT_EQ(m.book.action, Action::ChooseBook);
  EXPECT_TRUE(m.book.title.empty());
  EXPECT_EQ(m.focusAt(1), Action::ChooseBook);
}

TEST(HomeModelDeskTest, FocusRowIsReadyWithNoSession) {
  const auto m = buildDesk(Inputs{});
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::Ready);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Start);
  EXPECT_EQ(m.pomodoro.minutes, FocusSession::kDefaultWorkMinutes);
  EXPECT_FALSE(m.pomodoro.inverted);
}

TEST(HomeModelDeskTest, FocusRowWithoutAClockSaysSo) {
  Inputs in;
  in.focus.clockSet = false;
  EXPECT_TRUE(buildDesk(in).pomodoro.clockMissing);
}

TEST(HomeModelDeskTest, FocusRowPerSessionState) {
  using Phase = FocusSession::Phase;
  using Status = FocusSession::Status;
  struct Case {
    Phase phase;
    Status status;
    PomodoroKind kind;
    PomodoroCommand command;
    bool inverted;
  };
  const Case cases[] = {
      {Phase::Work, Status::Running, PomodoroKind::Working, PomodoroCommand::Pause, true},
      {Phase::Work, Status::Paused, PomodoroKind::WorkPaused, PomodoroCommand::Resume, false},
      {Phase::Work, Status::AwaitingNext, PomodoroKind::WorkEnded, PomodoroCommand::StartBreak, false},
      {Phase::Break, Status::Running, PomodoroKind::Break, PomodoroCommand::Pause, true},
      {Phase::Break, Status::Paused, PomodoroKind::BreakPaused, PomodoroCommand::Resume, false},
      {Phase::Break, Status::AwaitingNext, PomodoroKind::BreakEnded, PomodoroCommand::StartWork, false},
  };
  for (const Case& c : cases) {
    const auto m = buildDesk(withFocus(c.phase, c.status, 600));
    EXPECT_EQ(m.pomodoro.kind, c.kind);
    EXPECT_EQ(m.pomodoro.primary, c.command);
    EXPECT_EQ(m.pomodoro.inverted, c.inverted);
  }
}

TEST(HomeModelDeskTest, RunningFocusRowCarriesMinutesLeftAndProgress) {
  const auto m = buildDesk(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 18 * 60 + 42));
  EXPECT_EQ(m.pomodoro.minutes, 19);
  const int total = FocusSession::kDefaultWorkMinutes * 60;
  EXPECT_EQ(m.pomodoro.progressPermille, (total - (18 * 60 + 42)) * 1000 / total);
}

TEST(HomeModelDeskTest, SharesClockBatteryAndPomodoroWithTheHandheldModel) {
  Inputs in = withTime(10, 42);
  in.batteryPercent = 72;
  in.focus.phase = FocusSession::Phase::Work;
  in.focus.status = FocusSession::Status::Running;
  in.focus.remainingSeconds = 1200;
  const auto handheld = buildHandheld(in);
  const auto desk = buildDesk(in);
  EXPECT_STREQ(desk.clock.digits, handheld.clock.digits);
  EXPECT_EQ(desk.battery.percent, handheld.battery.percent);
  EXPECT_EQ(desk.pomodoro.minutes, handheld.pomodoro.minutes);
  EXPECT_EQ(desk.contentKey(), handheld.contentKey());
}

TEST(HomeModelDeskTest, ContentKeyChangesPerMinuteButNotWithBattery) {
  Inputs a = withTime(10, 42);
  a.batteryPercent = 72;
  Inputs b = withTime(10, 43);
  b.batteryPercent = 72;
  Inputs c = withTime(10, 42);
  c.batteryPercent = 40;
  EXPECT_NE(buildDesk(a).contentKey(), buildDesk(b).contentKey());
  EXPECT_EQ(buildDesk(a).contentKey(), buildDesk(c).contentKey());
}
