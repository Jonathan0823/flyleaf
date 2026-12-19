#include <gtest/gtest.h>

#include <cstring>

#include "util/ClockText.h"

using namespace clocktext;

TEST(ClockTextTest, DeskDateEnglishLayoutWithAndWithoutYear) {
  char buf[48];
  ASSERT_TRUE(formatDeskDate(buf, sizeof(buf), "%d %s", "%d %s %d", 4, "Dec", 2027));
  EXPECT_STREQ(buf, "4 Dec 2027");
  ASSERT_TRUE(formatDeskDate(buf, sizeof(buf), "%d %s", "%d %s %d", 4, "Dec", 0));
  EXPECT_STREQ(buf, "4 Dec");
}

TEST(ClockTextTest, DeskDateFormatsDecideTheWordOrder) {
  char buf[48];
  ASSERT_TRUE(formatDeskDate(buf, sizeof(buf), "%d. %s", "%d. %s %d", 4, "Dez", 2027));
  EXPECT_STREQ(buf, "4. Dez 2027");
}

TEST(ClockTextTest, AMalformedDeskDateFormatFallsBackToTheEnglishLayout) {
  char buf[48];
  ASSERT_TRUE(formatDeskDate(buf, sizeof(buf), "%s %d", "%s %d %s", 4, "Dec", 2027));
  EXPECT_STREQ(buf, "4 Dec 2027");
  ASSERT_TRUE(formatDeskDate(buf, sizeof(buf), "%s %d", "%d %s %d", 4, "Dec", 0));
  EXPECT_STREQ(buf, "4 Dec");
  ASSERT_TRUE(formatDeskDate(buf, sizeof(buf), "%n", "%n%n", 4, "Dec", 2027));
  EXPECT_STREQ(buf, "4 Dec 2027");
  ASSERT_TRUE(formatDeskDate(buf, sizeof(buf), nullptr, nullptr, 4, "Dec", 0));
  EXPECT_STREQ(buf, "4 Dec");
}

TEST(ClockTextTest, DeskDateThatDoesNotFitIsReported) {
  char buf[4];
  EXPECT_FALSE(formatDeskDate(buf, sizeof(buf), "%d %s", "%d %s %d", 4, "December", 0));
}

TEST(ClockTextTest, TwelveHourClockWithEnglishSuffixes) {
  char buf[16];
  ASSERT_TRUE(format12Hour(buf, sizeof(buf), 21, 5, "PM"));
  EXPECT_STREQ(buf, "9:05 PM");
  ASSERT_TRUE(format12Hour(buf, sizeof(buf), 0, 0, "AM"));
  EXPECT_STREQ(buf, "12:00 AM");
}

TEST(ClockTextTest, ALongerSuffixFits) {
  char buf[32];
  ASSERT_TRUE(format12Hour(buf, sizeof(buf), 9, 5, "vorm."));
  EXPECT_STREQ(buf, "9:05 vorm.");
  ASSERT_TRUE(format12Hour(buf, sizeof(buf), 13, 30, "ப.பி"));
  EXPECT_STREQ(buf, "1:30 ப.பி");
}

TEST(ClockTextTest, ATooSmallBufferIsRefusedNotCut) {
  char buf[7];
  memset(buf, 'x', sizeof(buf));
  EXPECT_FALSE(format12Hour(buf, sizeof(buf), 9, 5, "PM"));  // "9:05 PM" is 7 characters and needs 8 bytes
  EXPECT_STREQ(buf, "");
  char exact[8];
  EXPECT_TRUE(format12Hour(exact, sizeof(exact), 9, 5, "PM"));
  EXPECT_STREQ(exact, "9:05 PM");
  char small[12];
  EXPECT_FALSE(format12Hour(small, sizeof(small), 10, 5, "in the evening"));
  EXPECT_STREQ(small, "");
  EXPECT_FALSE(format12Hour(nullptr, 0, 9, 5, "PM"));
}
