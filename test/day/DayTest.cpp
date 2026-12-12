#include <gtest/gtest.h>

#include "ZoneGuard.h"
#include "day/Day.h"

using namespace localday;

namespace {
constexpr int64_t kHour = 3600;

int64_t utc(int year, int month, int day, int hour = 0, int minute = 0, int second = 0) {
  return tasks::dayOfCivil(year, month, day) * 86400 + hour * kHour + minute * 60 + second;
}

int64_t dayOfCivil(int year, int month, int day) { return tasks::dayOfCivil(year, month, day); }

constexpr const char* kJakarta = "WIB-7";                        // no daylight saving
constexpr const char* kBerlin = "CET-1CEST,M3.5.0,M10.5.0/3";    // 2026: forward 29 Mar, back 25 Oct
constexpr const char* kNewYork = "EST5EDT,M3.2.0,M11.1.0";       // 2026: forward 8 Mar, back 1 Nov
constexpr const char* kSydney = "AEST-10AEDT,M10.1.0,M4.1.0/3";  // 2026: back 5 Apr, forward 4 Oct
}  // namespace

TEST(Day, UtcDayRunsMidnightToMidnight) {
  ZoneGuard zone("UTC0");
  const int64_t day = dayOfCivil(2026, 8, 15);
  EXPECT_EQ(startOfDay(day), utc(2026, 8, 15));
  const DayBounds b = boundsOfDay(day);
  EXPECT_EQ(b.from, utc(2026, 8, 15));
  EXPECT_EQ(b.to, utc(2026, 8, 16));
}

TEST(Day, ZoneWithoutDaylightSavingKeepsEveryDay24Hours) {
  ZoneGuard zone(kJakarta);
  for (const int64_t day : {dayOfCivil(2026, 3, 29), dayOfCivil(2026, 8, 15), dayOfCivil(2026, 10, 25)}) {
    const DayBounds b = boundsOfDay(day);
    EXPECT_EQ(b.to - b.from, 24 * kHour);
  }
  const DayBounds b = boundsOfDay(dayOfCivil(2026, 8, 15));
  EXPECT_EQ(b.from, utc(2026, 8, 14, 17));  // local midnight is 17:00 UTC the evening before
}

TEST(Day, DayLastsTwentyThreeHoursWhenTheClocksGoForward) {
  {
    ZoneGuard zone(kBerlin);
    const DayBounds b = boundsOfDay(dayOfCivil(2026, 3, 29));
    EXPECT_EQ(b.from, utc(2026, 3, 28, 23));  // midnight CET
    EXPECT_EQ(b.to, utc(2026, 3, 29, 22));    // midnight CEST
    EXPECT_EQ(b.to - b.from, 23 * kHour);
  }
  {
    ZoneGuard zone(kNewYork);
    const DayBounds b = boundsOfDay(dayOfCivil(2026, 3, 8));
    EXPECT_EQ(b.from, utc(2026, 3, 8, 5));
    EXPECT_EQ(b.to, utc(2026, 3, 9, 4));
    EXPECT_EQ(b.to - b.from, 23 * kHour);
  }
  {
    ZoneGuard zone(kSydney);
    const DayBounds b = boundsOfDay(dayOfCivil(2026, 10, 4));
    EXPECT_EQ(b.from, utc(2026, 10, 3, 14));
    EXPECT_EQ(b.to, utc(2026, 10, 4, 13));
    EXPECT_EQ(b.to - b.from, 23 * kHour);
  }
}

TEST(Day, DayLastsTwentyFiveHoursWhenTheClocksGoBack) {
  {
    ZoneGuard zone(kBerlin);
    const DayBounds b = boundsOfDay(dayOfCivil(2026, 10, 25));
    EXPECT_EQ(b.from, utc(2026, 10, 24, 22));  // midnight CEST
    EXPECT_EQ(b.to, utc(2026, 10, 25, 23));    // midnight CET
    EXPECT_EQ(b.to - b.from, 25 * kHour);
  }
  {
    ZoneGuard zone(kNewYork);
    const DayBounds b = boundsOfDay(dayOfCivil(2026, 11, 1));
    EXPECT_EQ(b.from, utc(2026, 11, 1, 4));
    EXPECT_EQ(b.to, utc(2026, 11, 2, 5));
    EXPECT_EQ(b.to - b.from, 25 * kHour);
  }
  {
    ZoneGuard zone(kSydney);
    const DayBounds b = boundsOfDay(dayOfCivil(2026, 4, 5));
    EXPECT_EQ(b.from, utc(2026, 4, 4, 13));
    EXPECT_EQ(b.to, utc(2026, 4, 5, 14));
    EXPECT_EQ(b.to - b.from, 25 * kHour);
  }
}

// These zones change their clocks at midnight, so 00:00 can be skipped or happen twice.
TEST(Day, ClockChangesAtMidnightKeepTheDayWhole) {
  {
    ZoneGuard zone("AZOT1AZOST,M3.5.0/0,M10.5.0/1");                // Azores
    const DayBounds spring = boundsOfDay(dayOfCivil(2026, 3, 29));  // starts at 01:00
    EXPECT_EQ(spring.from, utc(2026, 3, 29, 1));
    EXPECT_EQ(spring.to, utc(2026, 3, 30, 0));
    const DayBounds autumn = boundsOfDay(dayOfCivil(2026, 10, 25));  // 00:00 to 01:00 happens twice
    EXPECT_EQ(autumn.from, utc(2026, 10, 25, 0));
    EXPECT_EQ(autumn.to, utc(2026, 10, 26, 1));
  }
  {
    ZoneGuard zone("EET-2EEST,M4.5.5/0,M10.5.4/24");  // Cairo
    const DayBounds spring = boundsOfDay(dayOfCivil(2026, 4, 24));
    EXPECT_EQ(spring.from, utc(2026, 4, 23, 22));
    EXPECT_EQ(spring.to, utc(2026, 4, 24, 21));
    const DayBounds autumn = boundsOfDay(dayOfCivil(2026, 10, 29));
    EXPECT_EQ(autumn.from, utc(2026, 10, 28, 21));
    EXPECT_EQ(autumn.to, utc(2026, 10, 29, 22));
  }
  {
    ZoneGuard zone("CLT4CLST,M9.1.6/24,M4.1.6/24");  // Santiago
    const DayBounds spring = boundsOfDay(dayOfCivil(2026, 9, 6));
    EXPECT_EQ(spring.from, utc(2026, 9, 6, 4));
    EXPECT_EQ(spring.to, utc(2026, 9, 7, 3));
    const DayBounds autumn = boundsOfDay(dayOfCivil(2026, 4, 4));
    EXPECT_EQ(autumn.from, utc(2026, 4, 4, 3));
    EXPECT_EQ(autumn.to, utc(2026, 4, 5, 4));
  }
}

TEST(Day, EveryMomentFallsInsideItsOwnBounds) {
  ZoneGuard zone(kBerlin);
  // Every 20 minutes across both clock changes: the bounds hold the moment and last 23 to 25 hours.
  for (int64_t t = utc(2026, 3, 27); t < utc(2026, 4, 1); t += 20 * 60) {
    const DayBounds b = boundsAt(t);
    ASSERT_LE(b.from, t);
    ASSERT_GT(b.to, t);
    ASSERT_GE(b.to - b.from, 23 * kHour);
    ASSERT_LE(b.to - b.from, 25 * kHour);
  }
  for (int64_t t = utc(2026, 10, 23); t < utc(2026, 10, 28); t += 20 * 60) {
    const DayBounds b = boundsAt(t);
    ASSERT_LE(b.from, t);
    ASSERT_GT(b.to, t);
  }
}

TEST(Day, MomentsAroundMidnightBelongToTheRightDay) {
  ZoneGuard zone(kJakarta);
  const int64_t midnight = utc(2026, 8, 15, 17);  // 00:00 on 16 Aug, UTC+7
  const int64_t aug15 = dayOfCivil(2026, 8, 15);
  EXPECT_EQ(dayOf(midnight - 1), aug15);
  EXPECT_EQ(dayOf(midnight), aug15 + 1);
  EXPECT_EQ(dayOf(midnight + 1), aug15 + 1);
  EXPECT_EQ(dayOf(midnight + 24 * kHour - 1), aug15 + 1);
  EXPECT_EQ(dayOf(midnight + 24 * kHour), aug15 + 2);
  EXPECT_EQ(boundsAt(midnight - 1).to, midnight);
  EXPECT_EQ(boundsAt(midnight).from, midnight);
}

TEST(Day, MomentsAroundMidnightOnAClockChangeDay) {
  ZoneGuard zone(kBerlin);
  const int64_t mar29 = dayOfCivil(2026, 3, 29);
  const int64_t midnight = utc(2026, 3, 28, 23);
  EXPECT_EQ(dayOf(midnight - 1), mar29 - 1);
  EXPECT_EQ(dayOf(midnight), mar29);
  const int64_t nextMidnight = utc(2026, 3, 29, 22);  // 23 hours later
  EXPECT_EQ(dayOf(nextMidnight - 1), mar29);
  EXPECT_EQ(dayOf(nextMidnight), mar29 + 1);
}

TEST(Day, MonthAndYearEndsRollOver) {
  ZoneGuard zone(kBerlin);
  const int64_t jan31 = dayOfCivil(2026, 1, 31);
  EXPECT_EQ(dayOf(utc(2026, 1, 31, 22, 59, 59)), jan31);  // 23:59:59 local
  EXPECT_EQ(dayOf(utc(2026, 1, 31, 23)), jan31 + 1);      // 00:00 on 1 Feb
  EXPECT_EQ(jan31 + 1, dayOfCivil(2026, 2, 1));
  EXPECT_EQ(dayOf(utc(2026, 12, 31, 22, 59, 59)), dayOfCivil(2026, 12, 31));
  EXPECT_EQ(dayOf(utc(2026, 12, 31, 23)), dayOfCivil(2027, 1, 1));
  EXPECT_EQ(boundsOfDay(dayOfCivil(2026, 12, 31)).to, boundsOfDay(dayOfCivil(2027, 1, 1)).from);
  EXPECT_EQ(startOfDay(dayOfCivil(2027, 1, 1)), utc(2026, 12, 31, 23));
}

TEST(Day, EachMomentUsesTheOffsetInForceThen) {
  ZoneGuard zone(kBerlin);
  // 22:30 UTC on 10 Mar is 23:30 local in winter (UTC+1); the summer offset (UTC+2) would call it the next Day.
  EXPECT_EQ(dayOf(utc(2026, 3, 10, 22, 30)), dayOfCivil(2026, 3, 10));
  EXPECT_EQ(dayOf(utc(2026, 7, 10, 22, 30)), dayOfCivil(2026, 7, 11));
}

TEST(Day, ContextNamesTheLocalDay) {
  ZoneGuard zone(kJakarta);
  const tasks::DayContext ctx = contextAt(utc(2026, 8, 15, 17, 30));
  EXPECT_TRUE(ctx.valid);
  EXPECT_EQ(ctx.today, dayOfCivil(2026, 8, 16));
  EXPECT_EQ(ctx.utcOffset, 7 * 3600);
  EXPECT_EQ(ctx.now, utc(2026, 8, 15, 17, 30));
}

TEST(Day, UnsetClockGivesNoDay) {
  ZoneGuard zone(kBerlin);
  EXPECT_FALSE(contextAt(0).valid);
  EXPECT_FALSE(contextAt(1'700'000'000).valid);  // before 2026
  EXPECT_TRUE(contextAt(utc(2026, 6, 1)).valid);
}

TEST(Day, ChangedNoticesANewDayAndAClockThatBecameSet) {
  ZoneGuard zone(kJakarta);
  const tasks::DayContext morning = contextAt(utc(2026, 8, 15, 1));
  EXPECT_FALSE(changed(morning, contextAt(utc(2026, 8, 15, 10))));
  EXPECT_TRUE(changed(morning, contextAt(utc(2026, 8, 15, 17))));  // local midnight passed
  EXPECT_TRUE(changed(contextAt(0), morning));
  EXPECT_TRUE(changed(morning, contextAt(0)));
  EXPECT_FALSE(changed(contextAt(0), contextAt(5)));
}
