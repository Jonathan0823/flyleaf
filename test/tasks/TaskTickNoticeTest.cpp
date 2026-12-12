#include <gtest/gtest.h>

#include "TaskTickNotice.h"

using namespace tasks;
using R = TaskList::Result;
using Kind = TickNotice::Kind;

TEST(TaskTickNotice, APlainTaskTickedSaysNothing) { EXPECT_EQ(tickNotice(R::Ok, std::nullopt).kind, Kind::None); }

TEST(TaskTickNotice, ARecurringTaskTickedShowsItsNextDueDay) {
  const TickNotice notice = tickNotice(R::Ok, 20500);
  EXPECT_EQ(notice.kind, Kind::NextDue);
  EXPECT_EQ(notice.dueDay, 20500);
}

TEST(TaskTickNotice, ATaskThatNoLongerExistsSaysNothing) {
  EXPECT_EQ(tickNotice(R::NotFound, std::nullopt).kind, Kind::None);
  EXPECT_EQ(tickNotice(R::BadTitle, std::nullopt).kind, Kind::None);
}

TEST(TaskTickNotice, AnUnsetClockAsksForTheClock) {
  EXPECT_EQ(tickNotice(R::NoClock, std::nullopt).kind, Kind::SetClock);
}

TEST(TaskTickNotice, EveryFailureGivesItsOwnReason) {
  EXPECT_EQ(tickNotice(R::CapReached, std::nullopt).kind, Kind::Limit);
  EXPECT_EQ(tickNotice(R::NewerSchema, std::nullopt).kind, Kind::Newer);
  EXPECT_EQ(tickNotice(R::OutOfMemory, std::nullopt).kind, Kind::NoMemory);
  EXPECT_EQ(tickNotice(R::TooLarge, std::nullopt).kind, Kind::SaveFailed);
  EXPECT_EQ(tickNotice(R::DueOutOfRange, std::nullopt).kind, Kind::SaveFailed);
  EXPECT_EQ(tickNotice(R::IoError, std::nullopt).kind, Kind::SaveFailed);
}

TEST(TaskTickNotice, AFailureNeverShowsADueDate) { EXPECT_EQ(tickNotice(R::IoError, 20500).kind, Kind::SaveFailed); }
