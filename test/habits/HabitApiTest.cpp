#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "HabitApi.h"
#include "HabitTicker.h"
#include "records/RecordId.h"

using namespace habits;
namespace api = habits::api;

namespace {
constexpr int64_t kNow = 1'790'000'000;
const char* kPath = "/.flyleaf/habits.jsonl";

struct Fixture {
  FakeRecordIo io;
  HabitList list{io};
  Fixture() { list.load(); }
  std::string created(const std::string& body, uint32_t random = 1) {
    const auto r = api::create(list, body, kNow, random);
    EXPECT_EQ(r.status, 201) << r.body;
    std::string id;
    records::fieldString(r.body, "id", id);
    return id;
  }
};

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
}  // namespace

TEST(HabitApi, CreateReturnsTheHabit) {
  Fixture f;
  const auto r = api::create(f.list, R"({"title":" Floss ","link":"read","amount":15})", kNow, 3);
  EXPECT_EQ(r.status, 201);
  std::string title, link;
  int64_t amount = 0;
  EXPECT_TRUE(records::fieldString(r.body, "title", title));
  EXPECT_EQ(title, "Floss");
  EXPECT_TRUE(records::fieldString(r.body, "link", link));
  EXPECT_EQ(link, "read");
  EXPECT_TRUE(records::fieldInt(r.body, "amount", amount));
  EXPECT_EQ(amount, 15);
}

TEST(HabitApi, ExpenseLinkRoundTripsThroughTheApi) {
  Fixture f;
  const auto r = api::create(f.list, R"({"title":"Spend","link":"expense","amount":1})", kNow, 3);
  ASSERT_EQ(r.status, 201) << r.body;
  std::string link;
  int64_t amount = 0;
  EXPECT_TRUE(records::fieldString(r.body, "link", link));
  EXPECT_EQ(link, "expense");
  EXPECT_TRUE(records::fieldInt(r.body, "amount", amount));
  EXPECT_EQ(amount, 1);
  // It survives a restart.
  HabitList again(f.io);
  ASSERT_TRUE(again.load());
  ASSERT_EQ(again.habits().size(), 1u);
  EXPECT_EQ(again.habits()[0].link, Link::Expense);
}

TEST(HabitApi, ExpenseLinkNeedsAThresholdOfExactlyOne) {
  Fixture f;
  EXPECT_EQ(api::create(f.list, R"({"title":"x","link":"expense","amount":2})", kNow, 1).status, 400);
  EXPECT_EQ(api::create(f.list, R"({"title":"x","link":"expense","amount":0})", kNow, 1).status, 400);
  EXPECT_EQ(api::create(f.list, R"({"title":"x","link":"expense"})", kNow, 1).status, 400);
  const std::string id = f.created(R"({"title":"a"})");
  EXPECT_EQ(api::update(f.list, id, R"({"link":"expense","amount":1})", kNow + 1).status, 200);
  EXPECT_EQ(f.list.find(id)->link, Link::Expense);
  EXPECT_EQ(api::update(f.list, id, R"({"amount":3})", kNow + 2).status, 400);
}

TEST(HabitApi, PlainHabitHasNullLink) {
  Fixture f;
  const auto r = api::create(f.list, R"({"title":"x"})", kNow, 1);
  EXPECT_EQ(r.status, 201);
  EXPECT_TRUE(has(r.body, "\"link\":null"));
}

TEST(HabitApi, BadInputGets4xxAndLeavesTheFileAlone) {
  Fixture f;
  f.created(R"({"title":"keep"})");
  const std::string before = f.io.files[kPath];
  const char* bad[] = {
      "not json",
      R"({})",
      R"({"title":""})",
      R"({"title":5})",
      R"({"title":"x","link":"swim","amount":3})",
      R"({"title":"x","link":"read"})",
      R"({"title":"x","link":"read","amount":0})",
      R"({"title":"x","link":"focus","amount":21})",
      R"({"title":"x","link":"read","amount":"ten"})",
  };
  for (const char* body : bad) {
    const auto r = api::create(f.list, body, kNow, 2);
    EXPECT_GE(r.status, 400) << body;
    EXPECT_LT(r.status, 500) << body;
    EXPECT_EQ(f.io.files[kPath], before) << body;
  }
}

TEST(HabitApi, OversizedBodyIs413) {
  Fixture f;
  const auto r = api::create(f.list, "{\"title\":\"" + std::string(5000, 'a') + "\"}", kNow, 1);
  EXPECT_EQ(r.status, 413);
}

TEST(HabitApi, TheTwentyFirstHabitIs409AndNothingChanges) {
  Fixture f;
  for (uint32_t i = 0; i < kMaxHabits; ++i) f.created("{\"title\":\"h" + std::to_string(i) + "\"}", i + 1);
  const std::string before = f.io.files[kPath];
  const auto r = api::create(f.list, R"({"title":"extra"})", kNow, 77);
  EXPECT_EQ(r.status, 409);
  EXPECT_TRUE(has(r.body, "cap_reached"));
  EXPECT_EQ(f.io.files[kPath], before);
}

TEST(HabitApi, UpdateChangesTitleAndLink) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  auto r = api::update(f.list, id, R"({"title":"b","link":"focus","amount":2})", kNow + 1);
  EXPECT_EQ(r.status, 200) << r.body;
  EXPECT_EQ(f.list.find(id)->title, "b");
  EXPECT_EQ(f.list.find(id)->link, Link::Focus);
  r = api::update(f.list, id, R"({"amount":4})", kNow + 2);
  EXPECT_EQ(r.status, 200) << r.body;
  EXPECT_EQ(f.list.find(id)->amount, 4u);
  r = api::update(f.list, id, R"({"link":null})", kNow + 3);
  EXPECT_EQ(r.status, 200) << r.body;
  EXPECT_EQ(f.list.find(id)->link, Link::None);
}

TEST(HabitApi, UpdateRejectsNothingToChangeAndUnknownIds) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  EXPECT_EQ(api::update(f.list, id, R"({})", kNow).status, 400);
  EXPECT_EQ(api::update(f.list, records::makeId(kNow * 1000, 999), R"({"title":"b"})", kNow).status, 404);
  EXPECT_EQ(api::update(f.list, id, R"({"amount":5})", kNow).status, 400);  // not linked: an amount alone is no link
}

TEST(HabitApi, AStaleSaveLosesWith409) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  EXPECT_EQ(api::update(f.list, id, R"({"title":"new","u":1790000100})", kNow + 100).status, 200);
  const std::string before = f.io.files[kPath];
  const auto r = api::update(f.list, id, R"({"title":"old","u":1790000050})", kNow + 200);
  EXPECT_EQ(r.status, 409);
  EXPECT_TRUE(has(r.body, "stale"));
  EXPECT_TRUE(has(r.body, "\"title\":\"new\""));
  EXPECT_EQ(f.io.files[kPath], before);
}

TEST(HabitApi, ANewerSchemaHabitIs403) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  std::string text = f.io.files[kPath];
  text.replace(text.find("\"v\":1"), 5, "\"v\":2");
  f.io.files[kPath] = text;
  HabitList list(f.io);
  ASSERT_TRUE(list.load());
  EXPECT_EQ(api::update(list, id, R"({"title":"b"})", kNow).status, 403);
  EXPECT_EQ(api::remove(list, id, 0, kNow).status, 403);
  EXPECT_EQ(f.io.files[kPath], text);
  std::string out;
  TickLog ticks(f.io);
  TickBook book(ticks);
  api::listJson(list, book, tasks::makeDayContext(kNow, 0), [&](std::string_view piece) { out.append(piece); });
  EXPECT_TRUE(has(out, "\"readOnly\":true"));
}

TEST(HabitApi, DeleteMarksTheHabitDeleted) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  const auto r = api::remove(f.list, id, 0, kNow + 1);
  EXPECT_EQ(r.status, 200);
  EXPECT_EQ(f.list.find(id), nullptr);
  EXPECT_EQ(api::remove(f.list, id, 0, kNow + 2).status, 404);
  EXPECT_TRUE(has(f.io.files[kPath], "\"del\""));
}

TEST(HabitApi, ListIsStreamedAsOneJsonObject) {
  Fixture f;
  f.created(R"({"title":"a"})", 1);
  f.created(R"({"title":"b"})", 2);
  std::string out;
  TickLog ticks(f.io);
  TickBook book(ticks);
  api::listJson(f.list, book, tasks::makeDayContext(kNow, 0), [&](std::string_view piece) { out.append(piece); });
  EXPECT_TRUE(records::isCompleteObject(out)) << out;
  EXPECT_TRUE(has(out, "\"habits\":["));
}

// --- History and today's Tick (#152) -----------------------------------------------------------------

namespace {
constexpr int64_t kDayLen = 86400;

// Today is 2026-03-02 (offset 0), so the last 7 Days (Feb 24 .. Mar 2) cross a month boundary.
struct HistoryFixture {
  FakeRecordIo io;
  HabitList list{io};
  TickLog ticks{io};
  TickBook book{ticks};
  int64_t today = tasks::dayOfCivil(2026, 3, 2);
  int64_t now = today * kDayLen + 43200;
  tasks::DayContext ctx = tasks::makeDayContext(now, 0);
  std::string id;
  uint32_t nextRandom = 100;
  HistoryFixture() {
    list.load();
    list.add("Floss", Link::None, 0, now - 40 * kDayLen, 1, &id);
  }
  void tickDay(int64_t offset, bool automatic = false) {
    // A Tick's id comes from (now, random): give each one its own random so they don't collide.
    ASSERT_EQ(setTick(list, book, id, today + offset, true, automatic, ctx, ++nextRandom), TickResult::Ok);
  }
  std::string listed() {
    std::string out;
    api::listJson(list, book, ctx, [&](std::string_view piece) { out.append(piece); });
    return out;
  }
  api::Response tick(const std::string& body) { return api::tick(list, book, id, body, ctx, 9); }
};
}  // namespace

TEST(HabitApiHistory, ListCarriesTheDevicesDay) {
  HistoryFixture f;
  const std::string out = f.listed();
  EXPECT_TRUE(records::isCompleteObject(out)) << out;
  EXPECT_TRUE(has(out, "\"day\":\"2026-03-02\"")) << out;
}

TEST(HabitApiHistory, WeekIsOldestFirstEndingTodayAcrossAMonthBoundary) {
  HistoryFixture f;
  f.tickDay(-6);  // Feb 24
  f.tickDay(-3);  // Feb 27
  f.tickDay(-2);  // Feb 28
  f.tickDay(-1);  // Mar 1
  const std::string out = f.listed();
  EXPECT_TRUE(has(out, "\"week\":[true,false,false,true,true,true,false]")) << out;
}

TEST(HabitApiHistory, StreaksStayAliveWhileTodayIsPendingAndStopAtAMissedDay) {
  HistoryFixture f;
  f.tickDay(-3);
  f.tickDay(-2);
  f.tickDay(-1);
  std::string out = f.listed();
  EXPECT_TRUE(has(out, "\"streak\":3")) << out;
  EXPECT_TRUE(has(out, "\"best\":3")) << out;

  HistoryFixture g;
  g.tickDay(-5);
  g.tickDay(-4);
  g.tickDay(-3);  // Today and yesterday missed
  out = g.listed();
  EXPECT_TRUE(has(out, "\"streak\":0")) << out;
  EXPECT_TRUE(has(out, "\"best\":3")) << out;
}

TEST(HabitApiHistory, StreakCountsBackAcrossTheMonthBoundary) {
  HistoryFixture f;
  f.tickDay(-3);  // Feb 27
  f.tickDay(-2);
  f.tickDay(-1);
  f.tickDay(0);
  EXPECT_TRUE(has(f.listed(), "\"streak\":4"));
}

TEST(HabitApiHistory, TickingTodayShowsOnTheDeviceAndInTheResponse) {
  HistoryFixture f;
  const auto r = f.tick(R"({"on":true})");
  ASSERT_EQ(r.status, 200) << r.body;
  EXPECT_TRUE(has(r.body, "\"week\":[false,false,false,false,false,false,true]")) << r.body;
  EXPECT_TRUE(has(r.body, "\"streak\":1")) << r.body;
  EXPECT_TRUE(f.book.ticked(f.id, f.today));
  // Ticking again is a no-op, never a second Tick.
  EXPECT_EQ(f.tick(R"({"on":true})").status, 200);
  EXPECT_EQ(f.book.state(f.id, f.today), TickState::Live);
}

TEST(HabitApiHistory, UntickingTodayTakesTheTickBack) {
  HistoryFixture f;
  ASSERT_EQ(f.tick(R"({"on":true})").status, 200);
  const auto r = f.tick(R"({"on":false})");
  ASSERT_EQ(r.status, 200) << r.body;
  EXPECT_TRUE(has(r.body, "\"week\":[false,false,false,false,false,false,false]")) << r.body;
  EXPECT_FALSE(f.book.ticked(f.id, f.today));
}

TEST(HabitApiHistory, UntickingAnAutomaticTickHoldsForTheRestOfTheDay) {
  HistoryFixture f;
  f.tickDay(0, /*automatic=*/true);
  ASSERT_EQ(f.tick(R"({"on":false})").status, 200);
  EXPECT_EQ(f.book.state(f.id, f.today), TickState::UndoneAuto);
}

TEST(HabitApiHistory, AnotherDayThanTodayIsRejectedAndNothingIsWritten) {
  HistoryFixture f;
  const std::string before =
      f.io.files.count("/.flyleaf/ticks/2026-03.jsonl") ? f.io.files["/.flyleaf/ticks/2026-03.jsonl"] : "";
  for (const char* body : {R"({"on":true,"day":"2026-03-01"})", R"({"on":true,"day":"2026-03-03"})"}) {
    const auto r = f.tick(body);
    EXPECT_EQ(r.status, 400) << body;
    EXPECT_TRUE(has(r.body, "bad_day")) << r.body;
  }
  EXPECT_FALSE(f.book.ticked(f.id, f.today - 1));
  EXPECT_EQ(f.io.files.count("/.flyleaf/ticks/2026-03.jsonl") ? f.io.files["/.flyleaf/ticks/2026-03.jsonl"] : "",
            before);
  // Today spelled out is fine.
  EXPECT_EQ(f.tick(R"({"on":true,"day":"2026-03-02"})").status, 200);
}

TEST(HabitApiHistory, BadRequestsGet4xx) {
  HistoryFixture f;
  EXPECT_EQ(f.tick("not json").status, 400);
  EXPECT_EQ(f.tick(R"({})").status, 400);
  EXPECT_EQ(f.tick(R"({"on":"yes"})").status, 400);
  EXPECT_EQ(f.tick(R"({"on":true,"day":5})").status, 400);
  EXPECT_EQ(api::tick(f.list, f.book, records::makeId(kNow * 1000, 999), R"({"on":true})", f.ctx, 9).status, 404);
}

TEST(HabitApiHistory, AnUnreadableTickMonthIsUnknownHistoryNotUnticked) {
  HistoryFixture f;
  f.tickDay(-1);
  f.tickDay(0);
  f.io.failReads = true;
  TickBook fresh{f.ticks};  // nothing cached: the month must be read now
  std::string out;
  api::listJson(f.list, fresh, f.ctx, [&](std::string_view piece) { out.append(piece); });
  EXPECT_TRUE(records::isCompleteObject(out)) << out;
  EXPECT_TRUE(has(out, "\"week\":null,\"streak\":null")) << out;
  EXPECT_FALSE(has(out, "\"week\":[")) << out;
}

TEST(HabitApiHistory, MissingTickFilesAreAnEmptyHistory) {
  HistoryFixture f;
  const std::string out = f.listed();
  EXPECT_TRUE(has(out, "\"week\":[false,false,false,false,false,false,false]")) << out;
  EXPECT_TRUE(has(out, "\"streak\":0")) << out;
}

TEST(HabitApiHistory, ListCarriesTodaysReadingAndFocusTotals) {
  HistoryFixture f;
  DayTotals totals;
  int64_t askedRead = -1;
  int64_t askedFocus = -1;
  totals.readMinutes = [&](int64_t day, uint32_t& minutes) {
    askedRead = day;
    minutes = 12;
    return true;
  };
  totals.focusCompleted = [&](int64_t day, uint32_t& sessions) {
    askedFocus = day;
    sessions = 1;
    return true;
  };
  std::string out;
  api::listJson(f.list, f.book, f.ctx, [&](std::string_view piece) { out.append(piece); }, totals);
  EXPECT_TRUE(records::isCompleteObject(out)) << out;
  EXPECT_TRUE(has(out, "\"today\":{\"read\":12,\"focus\":1}")) << out;
  EXPECT_EQ(askedRead, f.today);
  EXPECT_EQ(askedFocus, f.today);
}

TEST(HabitApiHistory, AnUnreadableOrMissingTotalIsNull) {
  HistoryFixture f;
  DayTotals totals;
  totals.readMinutes = [](int64_t, uint32_t&) { return false; };
  std::string out;
  api::listJson(f.list, f.book, f.ctx, [&](std::string_view piece) { out.append(piece); }, totals);
  EXPECT_TRUE(has(out, "\"today\":{\"read\":null,\"focus\":null}")) << out;
  EXPECT_TRUE(has(f.listed(), "\"today\":{\"read\":null,\"focus\":null}"));
}

TEST(HabitApiHistory, WithoutADateNothingIsRecorded) {
  HistoryFixture f;
  const tasks::DayContext none = tasks::makeDayContext(0, 0);
  const auto r = api::tick(f.list, f.book, f.id, R"({"on":true})", none, 9);
  EXPECT_EQ(r.status, 409);
  EXPECT_TRUE(has(r.body, "no_clock"));
  std::string out;
  api::listJson(f.list, f.book, none, [&](std::string_view piece) { out.append(piece); });
  EXPECT_TRUE(records::isCompleteObject(out)) << out;
  EXPECT_TRUE(has(out, "\"day\":null")) << out;
  EXPECT_TRUE(has(out, "\"today\":null")) << out;
}

TEST(HabitApiHistory, ListNamesTheWeekStartForTheWebPages) {
  HistoryFixture f;
  std::string out;
  api::listJson(f.list, f.book, f.ctx, [&](std::string_view piece) { out.append(piece); });
  EXPECT_TRUE(has(out, "\"weekStart\":0,\"habits\":[")) << out;  // Monday by default
  out.clear();
  api::listJson(f.list, f.book, f.ctx, [&](std::string_view piece) { out.append(piece); }, {}, 6);
  EXPECT_TRUE(has(out, "\"weekStart\":6,\"habits\":[")) << out;
  EXPECT_TRUE(records::isCompleteObject(out)) << out;
  out.clear();
  api::listJson(f.list, f.book, tasks::makeDayContext(0, 0), [&](std::string_view piece) { out.append(piece); }, {}, 5);
  EXPECT_TRUE(has(out, "\"weekStart\":5,\"habits\":[")) << out;  // also without a clock
}
