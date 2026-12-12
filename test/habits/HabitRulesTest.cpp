#include <gtest/gtest.h>

#include "HabitRules.h"
#include "ZoneGuard.h"
#include "day/Day.h"
#include "records/RecordId.h"

using namespace habits;

// Every test in the HabitsTest binary runs in UTC unless it picks a zone with ZoneGuard.
[[maybe_unused]] static ::testing::Environment* const kUtcZone =
    ::testing::AddGlobalTestEnvironment(new UtcZoneEnvironment);

namespace {
constexpr int64_t kNow = 1'790'000'000;  // 2026-09-21

std::string idOf(uint32_t n) { return records::makeId(kNow * 1000, n); }

Habit linked(Link link, uint32_t amount) {
  Habit h;
  h.link = link;
  h.amount = amount;
  return h;
}
}  // namespace

TEST(HabitRules, NewHabitRoundTrips) {
  const std::string line = newHabitLine(idOf(1), kNow, "Stretch", Link::None, 0);
  Habit h;
  ASSERT_TRUE(parseHabit(line, h));
  EXPECT_EQ(h.title, "Stretch");
  EXPECT_EQ(h.link, Link::None);
  EXPECT_EQ(h.best, 0u);
  EXPECT_EQ(h.created, kNow);
}

TEST(HabitRules, LinkedHabitKeepsItsLink) {
  Habit h;
  ASSERT_TRUE(parseHabit(newHabitLine(idOf(1), kNow, "Read", Link::Reading, 20), h));
  EXPECT_EQ(h.link, Link::Reading);
  EXPECT_EQ(h.amount, 20u);
  ASSERT_TRUE(parseHabit(newHabitLine(idOf(2), kNow, "Focus", Link::Focus, 3), h));
  EXPECT_EQ(h.link, Link::Focus);
  EXPECT_EQ(h.amount, 3u);
}

TEST(HabitRules, OutOfRangeLinkReadsAsNotLinked) {
  Habit h;
  const std::string line =
      records::setFields(newHabitLine(idOf(1), kNow, "x", Link::None, 0), {{"link", "\"read\""}, {"n", "100000"}});
  ASSERT_TRUE(parseHabit(line, h));
  EXPECT_EQ(h.link, Link::None);
}

TEST(HabitRules, ValidLinkRanges) {
  EXPECT_TRUE(validLink(Link::None, 0));
  EXPECT_FALSE(validLink(Link::Reading, 0));
  EXPECT_TRUE(validLink(Link::Reading, 600));
  EXPECT_FALSE(validLink(Link::Reading, 601));
  EXPECT_TRUE(validLink(Link::Focus, 20));
  EXPECT_FALSE(validLink(Link::Focus, 21));
}

TEST(HabitRules, DeletedOrForeignLinesAreNotHabits) {
  const std::string line = newHabitLine(idOf(1), kNow, "x", Link::None, 0);
  Habit h;
  EXPECT_FALSE(parseHabit(records::withDeleted(line, kNow + 1), h));
  EXPECT_FALSE(parseHabit(records::setFields(line, {{"t", "\"task\""}}), h));
}

TEST(HabitRules, EditKeepsUnknownMembersAndSetsTheLink) {
  const std::string line =
      records::setFields(newHabitLine(idOf(1), kNow, "Old", Link::None, 0), {{"future", "{\"a\":[1,2]}"}});
  HabitEdit edit;
  edit.title = "New";
  edit.setLink = true;
  edit.link = Link::Focus;
  edit.amount = 2;
  const std::string out = withEdit(line, edit, kNow + 5);
  Habit h;
  ASSERT_TRUE(parseHabit(out, h));
  EXPECT_EQ(h.title, "New");
  EXPECT_EQ(h.link, Link::Focus);
  EXPECT_EQ(h.updated, kNow + 5);
  EXPECT_NE(out.find("\"future\":{\"a\":[1,2]}"), std::string::npos);
  edit = HabitEdit{};
  edit.setLink = true;
  ASSERT_TRUE(parseHabit(withEdit(out, edit, kNow + 6), h));
  EXPECT_EQ(h.link, Link::None);
}

TEST(HabitRules, BestIsStoredOnTheRecord) {
  const std::string line = newHabitLine(idOf(1), kNow, "x", Link::None, 0);
  Habit h;
  ASSERT_TRUE(parseHabit(withBest(line, 12, kNow + 1), h));
  EXPECT_EQ(h.best, 12u);
}

TEST(HabitRules, StartDayIsTheCreationDayOrTodayWithoutAClock) {
  Habit h;
  h.created = kNow;
  EXPECT_EQ(startDay(h, 99999), tasks::dayOf(kNow, 0));
  h.created = 0;
  EXPECT_EQ(startDay(h, 20000), 20000);
}

TEST(HabitRules, StartDayUsesTheOffsetInForceWhenTheHabitWasMade) {
  ZoneGuard zone("CET-1CEST,M3.5.0,M10.5.0/3");
  Habit h;
  h.created = tasks::dayOfCivil(2026, 3, 10) * 86400 + 22 * 3600 + 1800;  // 23:30 local on 10 Mar (UTC+1)
  const int64_t summerToday = tasks::dayOfCivil(2026, 7, 11);
  EXPECT_EQ(startDay(h, summerToday), tasks::dayOfCivil(2026, 3, 10));
}

TEST(HabitRules, EditChecksDate) {
  const auto ctx = tasks::makeDayContext(kNow, 0);
  const int64_t today = ctx.today;
  EXPECT_EQ(canEditDay(ctx, today, today - 10, kNoDay), EditCheck::Ok);
  EXPECT_EQ(canEditDay(ctx, today - 3, today - 10, today), EditCheck::Ok);
  EXPECT_EQ(canEditDay(ctx, today + 1, today - 10, kNoDay), EditCheck::Future);
  EXPECT_EQ(canEditDay(ctx, today - 11, today - 10, kNoDay), EditCheck::BeforeStart);
  // The clock went backwards past a saved Tick: don't record, ask for the date.
  EXPECT_EQ(canEditDay(ctx, today, today - 10, today + 2), EditCheck::ClockBehind);
  const auto unset = tasks::makeDayContext(0, 0);
  EXPECT_EQ(canEditDay(unset, 0, 0, kNoDay), EditCheck::ClockUnset);
}

TEST(LinkedHabit, ReadingNeedsTheMinutes) {
  const Habit h = linked(Link::Reading, 20);
  EXPECT_FALSE(linkedMet(h, 19, 99));
  EXPECT_TRUE(linkedMet(h, 20, 0));
}

TEST(LinkedHabit, FocusNeedsCompletedSessions) {
  const Habit h = linked(Link::Focus, 2);
  EXPECT_FALSE(linkedMet(h, 999, 1));
  EXPECT_TRUE(linkedMet(h, 0, 2));
}

TEST(LinkedHabit, ExpenseLinkRoundTripsWithAFixedThresholdOfOne) {
  Habit h;
  const std::string line = newHabitLine(idOf(3), kNow, "Spend log", Link::Expense, 1);
  EXPECT_NE(line.find("\"link\":\"expense\""), std::string::npos);
  EXPECT_NE(line.find("\"n\":1"), std::string::npos);
  ASSERT_TRUE(parseHabit(line, h));
  EXPECT_EQ(h.link, Link::Expense);
  EXPECT_EQ(h.amount, 1u);
  EXPECT_TRUE(validLink(Link::Expense, 1));
  EXPECT_FALSE(validLink(Link::Expense, 0));
  EXPECT_FALSE(validLink(Link::Expense, 2));
}

TEST(LinkedHabit, ExpenseLinkWithAnotherThresholdReadsAsAPlainHabit) {
  Habit h;
  ASSERT_TRUE(parseHabit(newHabitLine(idOf(4), kNow, "Spend log", Link::Expense, 2), h));
  EXPECT_EQ(h.link, Link::None);
}

TEST(LinkedHabit, ExpenseNeedsAnExpenseOnTheDay) {
  const Habit h = linked(Link::Expense, 1);
  EXPECT_FALSE(linkedMet(h, 999, 99, 0));
  EXPECT_TRUE(linkedMet(h, 0, 0, 1));
  EXPECT_FALSE(linkedMet(linked(Link::Reading, 20), 0, 0, 5));
}

TEST(LinkedHabit, PlainHabitsNeverTickThemselves) { EXPECT_FALSE(linkedMet(linked(Link::None, 0), 999, 999)); }

TEST(LinkedHabit, TicksOnlyWhenNothingIsOnFile) {
  const Habit h = linked(Link::Reading, 10);
  EXPECT_TRUE(shouldAutoTick(h, 10, 0, TickState::None));
  EXPECT_FALSE(shouldAutoTick(h, 10, 0, TickState::Live));
  EXPECT_FALSE(shouldAutoTick(h, 9, 0, TickState::None));
}

TEST(LinkedHabit, UndoHoldsForTheDay) {
  const Habit h = linked(Link::Reading, 10);
  EXPECT_FALSE(shouldAutoTick(h, 50, 0, TickState::UndoneAuto));
}

TEST(LinkedHabit, SessionOverMidnightBelongsToTheDayItStarted) {
  ZoneGuard zone("WIB-7");
  const int64_t midnight = localday::startOfDay(tasks::dayOfCivil(2026, 9, 22));  // local midnight, a UTC epoch
  const int64_t start = midnight - 600;                                           // 23:50
  const int64_t end = midnight + 600;                                             // 00:10 next Day
  EXPECT_EQ(sessionDay(start), tasks::dayOfCivil(2026, 9, 21));
  EXPECT_EQ(sessionDay(end), tasks::dayOfCivil(2026, 9, 22));
}

TEST(LinkedHabit, SessionBeforeAClockChangeKeepsItsDay) {
  ZoneGuard zone("CET-1CEST,M3.5.0,M10.5.0/3");
  const int64_t lateWinter = tasks::dayOfCivil(2026, 3, 10) * 86400 + 22 * 3600 + 1800;  // 23:30 local, UTC+1
  EXPECT_EQ(sessionDay(lateWinter), tasks::dayOfCivil(2026, 3, 10));
}
