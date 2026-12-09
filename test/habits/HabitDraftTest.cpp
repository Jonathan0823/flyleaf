#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "HabitDraft.h"

using namespace habits;

namespace {
constexpr int64_t kNow = 1'790'000'000;

struct Fixture {
  FakeRecordIo io;
  HabitList list{io};
  Fixture() { list.load(); }
};
}  // namespace

TEST(HabitDraft, LinkOfMapsTheChoice) {
  EXPECT_EQ(linkOf(LinkChoice::Manual), Link::None);
  EXPECT_EQ(linkOf(LinkChoice::Reading), Link::Reading);
  EXPECT_EQ(linkOf(LinkChoice::Focus), Link::Focus);
}

TEST(HabitDraft, AmountRangeMatchesTheLinkRules) {
  const AmountRange reading = amountRange(LinkChoice::Reading);
  EXPECT_EQ(reading.min, 1u);
  EXPECT_EQ(reading.max, kMaxReadMinutes);
  EXPECT_EQ(reading.initial, 20u);
  const AmountRange focus = amountRange(LinkChoice::Focus);
  EXPECT_EQ(focus.min, 1u);
  EXPECT_EQ(focus.max, kMaxFocusSessions);
  EXPECT_EQ(focus.initial, 2u);
  for (const AmountRange& r : {reading, focus}) {
    EXPECT_GE(r.initial, r.min);
    EXPECT_LE(r.initial, r.max);
    EXPECT_GE(r.smallStep, 1);
    EXPECT_GE(r.largeStep, r.smallStep);
  }
}

TEST(HabitDraft, ManualHasNoAmount) {
  const AmountRange manual = amountRange(LinkChoice::Manual);
  EXPECT_EQ(manual.max, 0u);
  EXPECT_EQ(manual.initial, 0u);
}

TEST(HabitDraft, AddsAManualHabitIgnoringTheAmount) {
  Fixture f;
  EXPECT_EQ(addHabit(f.list, "Stretch", LinkChoice::Manual, 99, kNow, 1), HabitList::Result::Ok);
  ASSERT_EQ(f.list.habits().size(), 1u);
  EXPECT_EQ(f.list.habits()[0].link, Link::None);
  EXPECT_EQ(f.list.habits()[0].amount, 0u);
}

TEST(HabitDraft, AddsALinkedHabit) {
  Fixture f;
  EXPECT_EQ(addHabit(f.list, "Read", LinkChoice::Reading, 25, kNow, 1), HabitList::Result::Ok);
  EXPECT_EQ(addHabit(f.list, "Focus", LinkChoice::Focus, 3, kNow, 2), HabitList::Result::Ok);
  ASSERT_EQ(f.list.habits().size(), 2u);
  EXPECT_EQ(f.list.habits()[0].link, Link::Reading);
  EXPECT_EQ(f.list.habits()[0].amount, 25u);
  EXPECT_EQ(f.list.habits()[1].link, Link::Focus);
  EXPECT_EQ(f.list.habits()[1].amount, 3u);
}

TEST(HabitDraft, ExpenseChoiceHasAFixedThresholdOfOne) {
  EXPECT_EQ(linkOf(LinkChoice::Expense), Link::Expense);
  const AmountRange r = amountRange(LinkChoice::Expense);
  EXPECT_EQ(r.min, 1u);
  EXPECT_EQ(r.max, 1u);
  EXPECT_EQ(r.initial, 1u);
  Fixture f;
  EXPECT_EQ(addHabit(f.list, "Spend", LinkChoice::Expense, 1, kNow, 1), HabitList::Result::Ok);
  EXPECT_EQ(addHabit(f.list, "Spend 2", LinkChoice::Expense, 2, kNow, 2), HabitList::Result::BadLink);
  ASSERT_EQ(f.list.habits().size(), 1u);
  EXPECT_EQ(f.list.habits()[0].link, Link::Expense);
  EXPECT_EQ(f.list.habits()[0].amount, 1u);
}

TEST(HabitDraft, RefusesAnAmountOutsideTheRange) {
  Fixture f;
  EXPECT_EQ(addHabit(f.list, "Read", LinkChoice::Reading, 601, kNow, 1), HabitList::Result::BadLink);
  EXPECT_EQ(addHabit(f.list, "Focus", LinkChoice::Focus, 0, kNow, 1), HabitList::Result::BadLink);
  EXPECT_EQ(addHabit(f.list, "Focus", LinkChoice::Focus, 21, kNow, 1), HabitList::Result::BadLink);
  EXPECT_TRUE(f.list.habits().empty());
}

TEST(HabitDraft, RefusesAnEmptyTitleAndTheTwentyFirstHabit) {
  Fixture f;
  EXPECT_EQ(addHabit(f.list, "  ", LinkChoice::Manual, 0, kNow, 1), HabitList::Result::BadTitle);
  for (uint32_t i = 0; i < kMaxHabits; ++i) {
    ASSERT_EQ(addHabit(f.list, "H" + std::to_string(i), LinkChoice::Manual, 0, kNow, i + 1), HabitList::Result::Ok);
  }
  EXPECT_EQ(addHabit(f.list, "One more", LinkChoice::Manual, 0, kNow, 99), HabitList::Result::CapReached);
}
