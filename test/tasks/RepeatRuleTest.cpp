#include <gtest/gtest.h>

#include "TaskRules.h"

using namespace tasks;

namespace {

int64_t D(int y, int m, int d) { return dayOfCivil(y, m, d); }

RepeatRule every(uint16_t n) {
  RepeatRule r;
  r.kind = RepeatRule::Kind::Every;
  r.every = n;
  return r;
}
RepeatRule weekdays(uint8_t mask) {
  RepeatRule r;
  r.kind = RepeatRule::Kind::Weekdays;
  r.weekdays = mask;
  return r;
}
RepeatRule monthDay(uint8_t d) {
  RepeatRule r;
  r.kind = RepeatRule::Kind::MonthDay;
  r.monthDay = d;
  return r;
}

constexpr uint8_t kMon = 1 << 0, kThu = 1 << 3, kSun = 1 << 6;

}  // namespace

TEST(RepeatRule, ParsesEachKindAndSerializesItBack) {
  RepeatRule r;
  ASSERT_TRUE(parseRepeat(R"({"every":3})", r));
  EXPECT_EQ(r.kind, RepeatRule::Kind::Every);
  EXPECT_EQ(r.every, 3);
  EXPECT_EQ(repeatJson(r), R"({"every":3})");

  ASSERT_TRUE(parseRepeat(R"({"wd":[3,0]})", r));
  EXPECT_EQ(r.kind, RepeatRule::Kind::Weekdays);
  EXPECT_EQ(r.weekdays, kMon | kThu);
  EXPECT_EQ(repeatJson(r), R"({"wd":[0,3]})");

  ASSERT_TRUE(parseRepeat(R"({"md":31})", r));
  EXPECT_EQ(r.kind, RepeatRule::Kind::MonthDay);
  EXPECT_EQ(r.monthDay, 31);
  EXPECT_EQ(repeatJson(r), R"({"md":31})");
  EXPECT_TRUE(r.active());
  EXPECT_FALSE(RepeatRule{}.active());
}

TEST(RepeatRule, RejectsMalformedAndOutOfRangeRules) {
  RepeatRule r;
  for (const char* bad :
       {R"({"every":0})", R"({"every":366})", R"({"every":-1})", R"({"every":"3"})", R"({"every":1.5})", R"({"wd":[]})",
        R"({"wd":[7]})", R"({"wd":[-1]})", R"({"wd":3})", R"({"wd":[0,])", R"({"md":0})", R"({"md":32})", R"({})",
        R"({"every":3,"md":4})", R"({"yearly":1})", R"([3])", "null", "", R"({"every":3)"}) {
    EXPECT_FALSE(parseRepeat(bad, r)) << bad;
  }
  EXPECT_TRUE(parseRepeat(R"({"every":365})", r));
  EXPECT_TRUE(parseRepeat(R"({"every":1})", r));
  EXPECT_TRUE(parseRepeat(R"({"md":1})", r));
  EXPECT_TRUE(parseRepeat(R"({"wd":[6]})", r));
}

TEST(RepeatRule, FirstOnOrAfterFindsTheNextMatchingDay) {
  const int64_t mon = D(2026, 1, 5);
  ASSERT_EQ(weekdayOfDay(mon), 0);
  EXPECT_EQ(firstOnOrAfter(every(3), mon + 1), mon + 1);
  EXPECT_EQ(firstOnOrAfter(weekdays(kMon | kThu), mon), mon);
  EXPECT_EQ(firstOnOrAfter(weekdays(kMon | kThu), mon + 1), mon + 3);
  EXPECT_EQ(firstOnOrAfter(weekdays(kMon | kThu), mon + 4), mon + 7);
  EXPECT_EQ(firstOnOrAfter(monthDay(15), D(2026, 1, 10)), D(2026, 1, 15));
  EXPECT_EQ(firstOnOrAfter(monthDay(15), D(2026, 1, 16)), D(2026, 2, 15));
  EXPECT_EQ(firstOnOrAfter(monthDay(31), D(2026, 2, 1)), D(2026, 2, 28));
  EXPECT_EQ(firstOnOrAfter(monthDay(31), D(2026, 2, 28)), D(2026, 2, 28));
  EXPECT_EQ(firstOnOrAfter(monthDay(31), D(2026, 12, 31)), D(2026, 12, 31));
  EXPECT_EQ(firstOnOrAfter(monthDay(1), D(2026, 12, 2)), D(2027, 1, 1));
}

TEST(NextDue, MonthEndFallsBackToTheLastDayAndRecovers) {
  EXPECT_EQ(nextDue(monthDay(31), D(2026, 1, 31), D(2026, 1, 31)), D(2026, 2, 28));
  EXPECT_EQ(nextDue(monthDay(31), D(2026, 2, 28), D(2026, 2, 28)), D(2026, 3, 31));
  EXPECT_EQ(nextDue(monthDay(31), D(2026, 3, 31), D(2026, 3, 31)), D(2026, 4, 30));
  EXPECT_EQ(nextDue(monthDay(30), D(2026, 12, 30), D(2026, 12, 30)), D(2027, 1, 30));
}

TEST(NextDue, LeapDayCases) {
  EXPECT_EQ(nextDue(monthDay(31), D(2028, 1, 31), D(2028, 1, 31)), D(2028, 2, 29));
  EXPECT_EQ(nextDue(monthDay(29), D(2028, 1, 29), D(2028, 1, 29)), D(2028, 2, 29));
  EXPECT_EQ(nextDue(monthDay(29), D(2027, 1, 29), D(2027, 1, 29)), D(2027, 2, 28));
  EXPECT_EQ(nextDue(monthDay(29), D(2028, 2, 29), D(2028, 2, 29)), D(2028, 3, 29));
  EXPECT_EQ(nextDue(every(1), D(2028, 2, 28), D(2028, 2, 28)), D(2028, 2, 29));
}

TEST(NextDue, EarliestAndLatestWeekday) {
  const int64_t mon = D(2026, 1, 5);
  // Monday only: always a week on.
  EXPECT_EQ(nextDue(weekdays(kMon), mon, mon), mon + 7);
  // Sunday only: due Sunday, ticked Sunday.
  const int64_t sun = mon + 6;
  ASSERT_EQ(weekdayOfDay(sun), 6);
  EXPECT_EQ(nextDue(weekdays(kSun), sun, sun), sun + 7);
  // Sunday and Monday: Sunday rolls to the next day (a Monday, crossing the week).
  EXPECT_EQ(nextDue(weekdays(kSun | kMon), sun, sun), sun + 1);
  // A single day every weekday set.
  EXPECT_EQ(nextDue(weekdays(0x7f), mon, mon), mon + 1);
}

TEST(NextDue, WeeklyMonThuTickedWednesdayGoesToThursday) {
  const int64_t mon = D(2026, 1, 5);
  EXPECT_EQ(nextDue(weekdays(kMon | kThu), mon, mon + 2), mon + 3);
}

TEST(NextDue, TickedEarlySkipsTheCurrentOccurrence) {
  const int64_t mon = D(2026, 1, 5);
  // Due Thursday, ticked Tuesday: the next one is the following Monday.
  EXPECT_EQ(nextDue(weekdays(kMon | kThu), mon + 3, mon + 1), mon + 7);
  // Every 3 days, due in 5 days, ticked today: counts from the due date.
  EXPECT_EQ(nextDue(every(3), mon + 5, mon), mon + 8);
  // Monthly on the 15th, due the 15th, ticked on the 10th.
  EXPECT_EQ(nextDue(monthDay(15), D(2026, 3, 15), D(2026, 3, 10)), D(2026, 4, 15));
}

TEST(NextDue, MissedOccurrencesCollapseIntoOne) {
  const int64_t mon = D(2026, 1, 5);
  // Weekly Mon/Thu, due Monday the 5th, ticked on Wednesday the 21st: next is Thursday the 22nd.
  EXPECT_EQ(nextDue(weekdays(kMon | kThu), mon, mon + 16), mon + 17);
  // Daily, three weeks overdue: tomorrow.
  EXPECT_EQ(nextDue(every(1), mon, mon + 21), mon + 22);
  // Every 3 days stays on its cadence from the old due date: 5 -> 8, 11, 14 ... 21 is past, 23 is next.
  EXPECT_EQ(nextDue(every(3), mon, mon + 16), mon + 18);
  // Overdue on exactly a cadence day still goes strictly after today.
  EXPECT_EQ(nextDue(every(3), mon, mon + 15), mon + 18);
  // Monthly 31st, due in January, ticked in April's last days.
  EXPECT_EQ(nextDue(monthDay(31), D(2026, 1, 31), D(2026, 4, 30)), D(2026, 5, 31));
}

TEST(NextDue, EveryNSpansAYearBoundary) {
  EXPECT_EQ(nextDue(every(10), D(2026, 12, 28), D(2026, 12, 28)), D(2027, 1, 7));
  EXPECT_EQ(nextDue(every(365), D(2026, 12, 31), D(2026, 12, 31)), D(2027, 12, 31));
  EXPECT_EQ(nextDue(every(365), D(2027, 12, 31), D(2027, 12, 31)), D(2028, 12, 30));  // 2028 is a leap year
}

TEST(NextDue, WeekdaySetsOnBothSidesOfAYearBoundary) {
  const int64_t thu = D(2026, 12, 31);
  ASSERT_EQ(weekdayOfDay(thu), 3);
  EXPECT_EQ(nextDue(weekdays(kThu), thu, thu), D(2027, 1, 7));
  EXPECT_EQ(nextDue(weekdays(kMon | kThu), thu, thu), D(2027, 1, 4));
}

// --- Task.rep ---------------------------------------------------------------------------

namespace {
std::string v2Line(const std::string& extra) {
  return "{\"id\":\"0123456789ABCDEF\",\"t\":\"task\",\"v\":2,\"c\":1790000000,\"u\":1790000000,\"title\":\"x\"," +
         extra + "}";
}
}  // namespace

TEST(TaskRep, AV2LineWithARuleParsesAsRecurring) {
  Task t;
  ASSERT_TRUE(parseTask(v2Line(R"("due":"2026-12-08","rep":{"wd":[0,3]})"), t));
  EXPECT_EQ(t.rep.kind, RepeatRule::Kind::Weekdays);
  EXPECT_EQ(t.rep.weekdays, 0b1001);
  EXPECT_EQ(t.version, 2u);
}

TEST(TaskRep, AMalformedRuleMakesAnOrdinaryTask) {
  Task t;
  for (const char* bad : {R"("rep":{"every":0})", R"("rep":{"wd":[9]})", R"("rep":"daily")", R"("rep":null)",
                          R"("rep":{"every":3,"md":2})"}) {
    ASSERT_TRUE(parseTask(v2Line(bad), t)) << bad;
    EXPECT_FALSE(t.rep.active()) << bad;
  }
}

TEST(TaskRep, AV1LineIgnoresARuleOldFirmwareCouldNotHonour) {
  Task t;
  const std::string line =
      "{\"id\":\"0123456789ABCDEF\",\"t\":\"task\",\"v\":1,\"c\":1,\"u\":1,\"title\":\"x\",\"rep\":{\"every\":3}}";
  ASSERT_TRUE(parseTask(line, t));
  EXPECT_FALSE(t.rep.active());
}

TEST(TaskRep, NewTasksAreWrittenAsV1) {
  Task t;
  ASSERT_TRUE(parseTask(newTaskLine("0123456789ABCDEF", 1'790'000'000, "x", true, 20000, false), t));
  EXPECT_EQ(t.version, 1u);
}

TEST(TaskRep, EditingARuleOnWritesV2AndOffWritesV1) {
  const std::string plain = newTaskLine("0123456789ABCDEF", 1'790'000'000, "x", true, 20000, false);
  TaskEdit on;
  on.rep = RepeatRule{RepeatRule::Kind::Every, 3, 0, 0};
  const std::string recurring = withEdit(plain, on, 1'790'000'100);
  Task t;
  ASSERT_TRUE(parseTask(recurring, t));
  EXPECT_EQ(t.version, 2u);
  EXPECT_EQ(t.rep.every, 3);
  EXPECT_NE(recurring.find(R"("rep":{"every":3})"), std::string::npos);

  TaskEdit off;
  off.rep = RepeatRule{};
  const std::string cleared = withEdit(recurring, off, 1'790'000'200);
  ASSERT_TRUE(parseTask(cleared, t));
  EXPECT_EQ(t.version, 1u);
  EXPECT_FALSE(t.rep.active());
  // Clearing a rule that was never there leaves the line without a rep member.
  EXPECT_EQ(withEdit(plain, off, 1'790'000'200).find("rep"), std::string::npos);
}

TEST(RepeatRule, AnyJsonWhitespaceIsAcceptedInsideTheObjectAndTheArray) {
  RepeatRule r;
  ASSERT_TRUE(parseRepeat("{\r\n\t\"wd\" :\n[ 0 ,\r\n\t3\n]\r\n}", r));
  EXPECT_EQ(r.kind, RepeatRule::Kind::Weekdays);
  EXPECT_EQ(r.weekdays, 1u | (1u << 3));
  ASSERT_TRUE(parseRepeat("{\"wd\":\n[\r6\t]}", r));
  EXPECT_EQ(r.weekdays, 1u << 6);
  ASSERT_TRUE(parseRepeat("\n{\"every\":\t3\r}\n", r));
  EXPECT_EQ(r.every, 3);
}

TEST(RepeatRule, EscapedMemberNamesMatchByTheirDecodedText) {
  RepeatRule r;
  ASSERT_TRUE(parseRepeat(R"({"\u0065very":3})", r));
  EXPECT_EQ(r.kind, RepeatRule::Kind::Every);
  EXPECT_EQ(r.every, 3);
  ASSERT_TRUE(parseRepeat(R"({"\u006dd":31})", r));
  EXPECT_EQ(r.kind, RepeatRule::Kind::MonthDay);
  EXPECT_FALSE(parseRepeat(R"({"\u0065ver":3})", r));
}

TEST(RepeatRule, OnlyDaysThatReadBackAreStorable) {
  EXPECT_TRUE(dayIsStorable(D(9999, 12, 31)));
  EXPECT_FALSE(dayIsStorable(D(9999, 12, 31) + 1));
  EXPECT_TRUE(dayIsStorable(D(0, 1, 1)));
  EXPECT_FALSE(dayIsStorable(D(0, 1, 1) - 1));
  int64_t back = 0;
  EXPECT_TRUE(parseDay(formatDay(D(9999, 12, 31)), back));
  EXPECT_FALSE(parseDay(formatDay(D(9999, 12, 31) + 1), back));
}

TEST(TaskRep, WithEditKeepsUAtTheFloorButStampsTheTickTime) {
  const std::string line = v2Line(R"("due":"2026-01-01","rep":{"every":1})");  // "u" is 1790000000
  TaskEdit tick;
  tick.stampTickTime = true;
  const std::string out = withEdit(line, tick, 1'789'999'900, 1'790'000'000);
  Task t;
  ASSERT_TRUE(parseTask(out, t)) << out;
  EXPECT_EQ(t.updated, 1'790'000'000);
  EXPECT_EQ(t.doneAt, 1'789'999'900);
}

TEST(TaskRep, ATickSavesTheStateBeforeItAndAnUntickRestoresIt) {
  const std::string line = v2Line(R"("due":"2026-01-01","pin":true,"rep":{"every":1})");
  TaskEdit tick;
  tick.stampTickTime = true;
  tick.setDue = true;
  tick.hasDue = true;
  tick.due = dayOfCivil(2026, 1, 2);
  tick.pinned = false;
  tick.undoHasDue = true;
  tick.undoDue = dayOfCivil(2026, 1, 1);
  tick.undoPinned = true;
  const std::string ticked = withEdit(line, tick, 1'790'000'100);
  Task t;
  ASSERT_TRUE(parseTask(ticked, t)) << ticked;
  EXPECT_EQ(t.undoTick, 1'790'000'100);
  EXPECT_EQ(t.doneAt, 1'790'000'100);
  EXPECT_TRUE(t.undoHasDue);
  EXPECT_EQ(t.undoDue, dayOfCivil(2026, 1, 1));
  EXPECT_TRUE(t.undoPinned);
  EXPECT_FALSE(t.pinned);

  const std::string back = withUntick(ticked, t, 1'790'000'200);
  Task u;
  ASSERT_TRUE(parseTask(back, u)) << back;
  EXPECT_EQ(u.due, dayOfCivil(2026, 1, 1));
  EXPECT_TRUE(u.pinned);
  EXPECT_EQ(u.doneAt, 0);
  EXPECT_EQ(u.undoTick, 0);
  EXPECT_EQ(u.updated, 1'790'000'200);
}

TEST(TaskRep, AnEditThatDoesNotTouchDueOrRuleLeavesTheLineWithoutUndoMembers) {
  const std::string line = v2Line(R"("due":"2026-01-01","rep":{"every":1})");
  TaskEdit title;
  title.title = "y";
  const std::string out = withEdit(line, title, 1'790'000'100);
  EXPECT_EQ(out.find("\"pt\""), std::string::npos) << out;
  TaskEdit due;
  due.setDue = true;
  due.hasDue = true;
  due.due = dayOfCivil(2026, 2, 1);
  EXPECT_EQ(withEdit(line, due, 1'790'000'100).find("\"pt\""), std::string::npos);  // nothing to drop
}

// --- The device's Repeat menu --------------------------------------------------------------

TEST(RepeatMenu, WeeklyAndMonthlyFollowTheAnchorDay) {
  const int64_t tue8 = D(2026, 12, 8);  // a Tuesday
  const RepeatMenu menu = repeatMenu(RepeatRule{}, tue8);
  EXPECT_EQ(menu.current, RepeatPreset::None);
  EXPECT_EQ(menu.weeklyDay, 1);
  EXPECT_EQ(menu.monthDay, 8);
  EXPECT_TRUE(sameRule(presetRule(RepeatPreset::Weekly, menu), weekdays(1 << 1)));
  EXPECT_TRUE(sameRule(presetRule(RepeatPreset::Monthly, menu), monthDay(8)));
  EXPECT_TRUE(sameRule(presetRule(RepeatPreset::Daily, menu), every(1)));
  EXPECT_TRUE(sameRule(presetRule(RepeatPreset::Workdays, menu), weekdays(0x1f)));
  EXPECT_FALSE(presetRule(RepeatPreset::None, menu).active());
}

TEST(RepeatMenu, AnExistingRuleKeepsItsDayAndIsTheCurrentRow) {
  const int64_t tue8 = D(2026, 12, 8);
  EXPECT_EQ(repeatMenu(every(1), tue8).current, RepeatPreset::Daily);
  EXPECT_EQ(repeatMenu(every(3), tue8).current, RepeatPreset::EveryN);
  EXPECT_EQ(repeatMenu(weekdays(0x1f), tue8).current, RepeatPreset::Workdays);
  EXPECT_EQ(repeatMenu(weekdays(kMon | kThu), tue8).current, RepeatPreset::ChooseDays);
  const RepeatMenu thursdays = repeatMenu(weekdays(kThu), tue8);
  EXPECT_EQ(thursdays.current, RepeatPreset::Weekly);
  EXPECT_EQ(thursdays.weeklyDay, 3);
  const RepeatMenu the31st = repeatMenu(monthDay(31), tue8);
  EXPECT_EQ(the31st.current, RepeatPreset::Monthly);
  EXPECT_EQ(the31st.monthDay, 31);
}

TEST(RepeatMenu, ValuesOutOfRangeGiveNoRule) {
  const RepeatMenu menu = repeatMenu(RepeatRule{}, D(2026, 12, 8));
  EXPECT_TRUE(sameRule(presetRule(RepeatPreset::EveryN, menu, 10), every(10)));
  EXPECT_FALSE(presetRule(RepeatPreset::EveryN, menu, 0).active());
  EXPECT_FALSE(presetRule(RepeatPreset::EveryN, menu, 366).active());
  EXPECT_TRUE(sameRule(presetRule(RepeatPreset::ChooseDays, menu, kMon | kSun), weekdays(kMon | kSun)));
  EXPECT_FALSE(presetRule(RepeatPreset::ChooseDays, menu, 0).active());
  EXPECT_FALSE(presetRule(RepeatPreset::ChooseDays, menu, 0x80).active());
}

TEST(RepeatMenu, SameRuleComparesOnlyTheMembersOfItsKind) {
  RepeatRule a = every(3);
  a.weekdays = 5;  // ignored for Every
  EXPECT_TRUE(sameRule(a, every(3)));
  EXPECT_FALSE(sameRule(every(3), every(4)));
  EXPECT_FALSE(sameRule(every(1), weekdays(0x7f)));
  EXPECT_TRUE(sameRule(RepeatRule{}, RepeatRule{}));
}
