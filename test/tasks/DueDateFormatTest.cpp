#include <gtest/gtest.h>

#include "DueDateFormat.h"
#include "TaskRules.h"

using namespace tasks;

namespace {

// English labels, as the device's translation table carries them.
const DueLabels kEnglish = {
    {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"},
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
    "%s %d %s",
    "%s %d %s %d",
};

}  // namespace

TEST(DueDateFormatTest, WeekdayDayAndMonthInTheCurrentYear) {
  EXPECT_EQ(formatDueDate(dayOfCivil(2026, 12, 4), 2026, kEnglish), "Fri 4 Dec");
}

TEST(DueDateFormatTest, TheYearAppearsWhenItIsNotTheCurrentYear) {
  EXPECT_EQ(formatDueDate(dayOfCivil(2027, 12, 4), 2026, kEnglish), "Sat 4 Dec 2027");
  EXPECT_EQ(formatDueDate(dayOfCivil(2025, 1, 31), 2026, kEnglish), "Fri 31 Jan 2025");
}

TEST(DueDateFormatTest, AnUnknownCurrentYearKeepsTheYearSoTheDateIsNotAmbiguous) {
  EXPECT_EQ(formatDueDate(dayOfCivil(2026, 12, 4), 0, kEnglish), "Fri 4 Dec 2026");
}

TEST(DueDateFormatTest, WeekdaysFollowTheCalendarAcrossLeapDays) {
  EXPECT_EQ(formatDueDate(dayOfCivil(2028, 2, 29), 2028, kEnglish), "Tue 29 Feb");
  EXPECT_EQ(formatDueDate(dayOfCivil(1970, 1, 1), 1970, kEnglish), "Thu 1 Jan");
  EXPECT_EQ(formatDueDate(dayOfCivil(2026, 12, 6), 2026, kEnglish), "Sun 6 Dec");
  EXPECT_EQ(formatDueDate(dayOfCivil(2026, 12, 7), 2026, kEnglish), "Mon 7 Dec");
}

TEST(DueDateFormatTest, TheFormatsDecideTheWordOrder) {
  DueLabels german = kEnglish;
  german.format = "%s, %d. %s";
  german.formatWithYear = "%s, %d. %s %d";
  EXPECT_EQ(formatDueDate(dayOfCivil(2026, 12, 4), 2026, german), "Fri, 4. Dec");
  EXPECT_EQ(formatDueDate(dayOfCivil(2027, 12, 4), 2026, german), "Sat, 4. Dec 2027");
}

TEST(DueDateFormatTest, AFormatWithTheWrongConversionsFallsBackToTheEnglishOrder) {
  DueLabels broken = kEnglish;
  broken.format = "%s %s %d";              // a string where the day is passed
  broken.formatWithYear = "%s %5d %s %d";  // a width
  EXPECT_EQ(formatDueDate(dayOfCivil(2026, 12, 4), 2026, broken), "Fri 4 Dec");
  EXPECT_EQ(formatDueDate(dayOfCivil(2027, 12, 4), 2026, broken), "Sat 4 Dec 2027");
}

TEST(DueDateFormatTest, FormatTakesChecksEveryConversionInOrder) {
  EXPECT_TRUE(formatTakes("%s %d %s", "sds"));
  EXPECT_TRUE(formatTakes("%s, %d. %s (100%%)", "sds"));
  EXPECT_FALSE(formatTakes("%s %d", "sds"));
  EXPECT_FALSE(formatTakes("%s %d %s %d", "sds"));
  EXPECT_FALSE(formatTakes("%d %s %s", "sds"));
  EXPECT_FALSE(formatTakes("%s %d %s %n", "sds"));
  EXPECT_FALSE(formatTakes("%s %d %s %", "sds"));
  EXPECT_FALSE(formatTakes(nullptr, "sds"));
}

TEST(DueDateFormatTest, NeverOverflowsAHugeDay) {
  const std::string text = formatDueDate(dayOfCivil(9999, 12, 31), 2026, kEnglish);
  EXPECT_FALSE(text.empty());
  EXPECT_NE(text.find("9999"), std::string::npos);
}
