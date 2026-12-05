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

TEST(HomeModelTest, TilesWithoutPluginsOrOpds) {
  const auto m = build(Inputs{});
  EXPECT_EQ(tilesOf(m),
            (std::vector<Tile>{Tile::Library, Tile::Files, Tile::Transfer, Tile::Settings, Tile::DeskMode}));
}

TEST(HomeModelTest, OpdsTileComesLastWhenServersExist) {
  Inputs in;
  in.hasOpds = true;
  const auto m = build(in);
  EXPECT_EQ(tilesOf(m), (std::vector<Tile>{Tile::Library, Tile::Files, Tile::Transfer, Tile::Settings, Tile::DeskMode,
                                           Tile::Opds}));
}

TEST(HomeModelTest, PluginsTileComesLastWhenEnabled) {
  Inputs in;
  in.hasPlugins = true;
  const auto m = build(in);
  EXPECT_EQ(tilesOf(m), (std::vector<Tile>{Tile::Library, Tile::Files, Tile::Transfer, Tile::Settings, Tile::DeskMode,
                                           Tile::Plugins}));
}

TEST(HomeModelTest, PluginsTakeTheLibrarySlotFromOpds) {
  Inputs in;
  in.hasPlugins = true;
  in.hasOpds = true;
  const auto m = build(in);
  EXPECT_EQ(m.tileCount, 6);
  EXPECT_EQ(m.tiles[5].tile, Tile::Plugins);
}

TEST(HomeModelTest, NeverMoreTilesThanTheGridHolds) {
  Inputs in;
  in.hasPlugins = true;
  in.hasOpds = true;
  EXPECT_LE(build(in).tileCount, HomeModel::kMaxTiles);
}

TEST(HomeModelTest, ToggleTileFollowsTheRequestedMode) {
  Inputs in;
  in.requestedMode = DeviceModeKind::Handheld;
  EXPECT_EQ(build(in).tiles[4].tile, Tile::DeskMode);
  in.requestedMode = DeviceModeKind::Desk;
  const auto m = build(in);
  EXPECT_EQ(m.tiles[4].tile, Tile::HandheldMode);
  EXPECT_EQ(m.tiles[4].action, Action::ToggleMode);
}

TEST(HomeModelTest, TileActionsMatchTheirTiles) {
  Inputs in;
  in.hasOpds = true;
  const auto m = build(in);
  EXPECT_EQ(m.tiles[0].action, Action::Library);
  EXPECT_EQ(m.tiles[1].action, Action::Files);
  EXPECT_EQ(m.tiles[2].action, Action::Transfer);
  EXPECT_EQ(m.tiles[3].action, Action::Settings);
  EXPECT_EQ(m.tiles[4].action, Action::ToggleMode);
  EXPECT_EQ(m.tiles[5].action, Action::Opds);
}

// ---- book card ----

TEST(HomeModelTest, NoCurrentBookGivesAChooseBookCardThatOpensTheLibrary) {
  const auto m = build(Inputs{});
  EXPECT_FALSE(m.book.present);
  EXPECT_EQ(m.book.action, Action::ChooseBook);
  EXPECT_TRUE(m.book.title.empty());
  EXPECT_EQ(m.book.progressPercent, -1);
}

TEST(HomeModelTest, CurrentBookCardCarriesTitleAuthorAndProgress) {
  const auto m = build(withBook());
  EXPECT_TRUE(m.book.present);
  EXPECT_EQ(m.book.action, Action::OpenBook);
  EXPECT_EQ(m.book.title, "Dune");
  EXPECT_EQ(m.book.author, "Frank Herbert");
  EXPECT_EQ(m.book.progressPercent, 42);
}

TEST(HomeModelTest, UnknownProgressHasNoBarAndHugeProgressClamps) {
  auto in = withBook();
  in.book.progressPercent = -1;
  EXPECT_EQ(build(in).book.progressPercent, -1);
  in.book.progressPercent = 250;
  EXPECT_EQ(build(in).book.progressPercent, 100);
}

TEST(HomeModelTest, BookDetailsAreIgnoredWithoutABook) {
  Inputs in;
  in.book.title = "Stale";
  in.book.present = false;
  EXPECT_TRUE(build(in).book.title.empty());
}

// ---- focus order (button navigation) ----

TEST(HomeModelTest, FocusOrderIsBookPomodoroThenTiles) {
  Inputs in = withBook();
  in.hasOpds = true;
  const auto m = build(in);
  ASSERT_EQ(m.focusCount, 8);
  EXPECT_EQ(m.focusAt(0), Action::OpenBook);
  EXPECT_EQ(m.focusAt(1), Action::PomodoroPrimary);
  EXPECT_EQ(m.focusAt(2), Action::Library);
  EXPECT_EQ(m.focusAt(7), Action::Opds);
  EXPECT_EQ(m.focusAt(8), Action::None);
  EXPECT_EQ(m.focusAt(-1), Action::None);
}

TEST(HomeModelTest, ConfirmOnTheDefaultSelectionResumesReadingInOneAction) {
  EXPECT_EQ(build(withBook()).focusAt(0), Action::OpenBook);
  EXPECT_EQ(build(Inputs{}).focusAt(0), Action::ChooseBook);
}

TEST(HomeModelTest, FocusIndexOfFindsStopsAndMissesAbsentOnes) {
  const auto m = build(Inputs{});
  EXPECT_EQ(m.focusIndexOf(Action::Settings), 5);
  EXPECT_EQ(m.focusIndexOf(Action::Opds), -1);
  EXPECT_EQ(m.focusIndexOf(Action::PomodoroPrimary), 1);
}

// ---- clock, date, battery ----

TEST(HomeModelTest, TwentyFourHourClock) {
  const auto m = build(withTime(9, 5));
  EXPECT_TRUE(m.clock.known);
  EXPECT_STREQ(m.clock.digits, "09:05");
  EXPECT_STREQ(m.clock.suffix, "");
  EXPECT_EQ(m.clock.minuteOfDay, 545);
}

TEST(HomeModelTest, TwelveHourClockDropsLeadingZeroAndAddsSuffix) {
  auto m = build(withTime(9, 5, true));
  EXPECT_STREQ(m.clock.digits, "9:05");
  EXPECT_STREQ(m.clock.suffix, "AM");
  m = build(withTime(0, 0, true));
  EXPECT_STREQ(m.clock.digits, "12:00");
  EXPECT_STREQ(m.clock.suffix, "AM");
  m = build(withTime(12, 30, true));
  EXPECT_STREQ(m.clock.digits, "12:30");
  EXPECT_STREQ(m.clock.suffix, "PM");
  m = build(withTime(23, 59, true));
  EXPECT_STREQ(m.clock.digits, "11:59");
  EXPECT_STREQ(m.clock.suffix, "PM");
}

TEST(HomeModelTest, UnsetClockShowsPlaceholderAndNoDate) {
  const auto m = build(Inputs{});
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
  const auto m = build(in);
  EXPECT_EQ(m.clock.weekday, 6);
  EXPECT_EQ(m.clock.month, 12);
  EXPECT_EQ(m.clock.day, 5);
}

TEST(HomeModelTest, OutOfRangeTimeIsClampedNotFormattedWild) {
  auto in = withTime(99, -5);
  const auto m = build(in);
  EXPECT_STREQ(m.clock.digits, "23:00");
}

TEST(HomeModelTest, BatteryKnownOnlyWhenReported) {
  Inputs in;
  EXPECT_FALSE(build(in).battery.known);
  in.batteryPercent = 72;
  const auto m = build(in);
  EXPECT_TRUE(m.battery.known);
  EXPECT_EQ(m.battery.percent, 72);
  in.batteryPercent = 140;
  EXPECT_EQ(build(in).battery.percent, 100);
}

// ---- Pomodoro bar ----

TEST(HomeModelTest, IdlePomodoroIsReadyWithTheWorkLength) {
  Inputs in;
  in.focus.workMinutes = 25;
  const auto m = build(in);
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
  EXPECT_TRUE(build(in).pomodoro.clockMissing);
}

TEST(HomeModelTest, RunningWorkIsInvertedWithMinutesLeftRoundedUpAndProgress) {
  // 18:42 left of 25:00 -> 19 min, 25% elapsed
  const auto m = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 18 * 60 + 42));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::Working);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Pause);
  EXPECT_TRUE(m.pomodoro.inverted);
  EXPECT_EQ(m.pomodoro.minutes, 19);
  EXPECT_EQ(m.pomodoro.progressPermille, 252);
}

TEST(HomeModelTest, PausedWorkOffersResumeAndIsNotInverted) {
  const auto m = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::Paused, 600));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::WorkPaused);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Resume);
  EXPECT_FALSE(m.pomodoro.inverted);
  EXPECT_EQ(m.pomodoro.minutes, 10);
}

TEST(HomeModelTest, BreakUsesTheBreakLengthForProgress) {
  auto in = withFocus(FocusSession::Phase::Break, FocusSession::Status::Running, 150);
  in.focus.breakMinutes = 5;
  const auto m = build(in);
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::Break);
  EXPECT_EQ(m.pomodoro.progressPermille, 500);
  EXPECT_EQ(m.pomodoro.minutes, 3);
}

TEST(HomeModelTest, PausedBreakOffersResume) {
  const auto m = build(withFocus(FocusSession::Phase::Break, FocusSession::Status::Paused, 120));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::BreakPaused);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::Resume);
}

TEST(HomeModelTest, EndedPhasesOfferTheNextOne) {
  auto m = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::AwaitingNext, 0));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::WorkEnded);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::StartBreak);
  EXPECT_EQ(m.pomodoro.progressPermille, -1);
  m = build(withFocus(FocusSession::Phase::Break, FocusSession::Status::AwaitingNext, 0));
  EXPECT_EQ(m.pomodoro.kind, PomodoroKind::BreakEnded);
  EXPECT_EQ(m.pomodoro.primary, PomodoroCommand::StartWork);
}

TEST(HomeModelTest, ProgressStaysInRangeWhenRemainingExceedsTheLength) {
  // A phase that began under a longer setting keeps counting down from more than today's length.
  const auto m = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 99 * 60));
  EXPECT_EQ(m.pomodoro.progressPermille, 0);
}

TEST(HomeModelTest, AFewSecondsLeftStillShowsOneMinute) {
  const auto m = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 5));
  EXPECT_EQ(m.pomodoro.minutes, 1);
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
  const auto k = build(a).contentKey();
  EXPECT_EQ(build(a).contentKey(), k);
  EXPECT_NE(build(withTime(10, 43)).contentKey(), k);
}

TEST(HomeModelTest, ContentKeyIgnoresBatteryAndSeconds) {
  auto a = withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 18 * 60 + 42);
  a.batteryPercent = 70;
  auto b = a;
  b.batteryPercent = 69;
  b.focus.remainingSeconds = 18 * 60 + 1;  // same displayed minute (19)
  EXPECT_EQ(build(a).contentKey(), build(b).contentKey());
}

TEST(HomeModelTest, ContentKeyChangesWithPomodoroState) {
  const auto idle = build(Inputs{}).contentKey();
  const auto running = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 600)).contentKey();
  const auto paused = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::Paused, 600)).contentKey();
  EXPECT_NE(idle, running);
  EXPECT_NE(running, paused);
  const auto later = build(withFocus(FocusSession::Phase::Work, FocusSession::Status::Running, 540)).contentKey();
  EXPECT_NE(running, later);
}
