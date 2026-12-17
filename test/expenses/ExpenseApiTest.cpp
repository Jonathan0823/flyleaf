#include <gtest/gtest.h>

#include <string>

#include "ExpenseApi.h"
#include "FakeRecordIo.h"
#include "records/RecordId.h"
#include "tasks/TaskRules.h"

using namespace expenses;
namespace api = expenses::api;

namespace {
constexpr int64_t kNow = 1'790'000'000;                                                // 2026-09-21 14:13 UTC
tasks::DayContext ctxAt(int64_t now) { return tasks::makeDayContext(now, 7 * 3600); }  // UTC+7
const tasks::DayContext kCtx = ctxAt(kNow);

struct Fixture {
  FakeRecordIo io;
  ExpenseLog log{io};
  std::string created(const std::string& body, uint32_t random = 1) {
    const auto r = api::create(log, body, kCtx, random);
    EXPECT_EQ(r.status, 201) << r.body;
    std::string id;
    records::fieldString(r.body, "id", id);
    return id;
  }
  MonthExpenses month(int y, int m) {
    MonthExpenses out;
    EXPECT_TRUE(log.load(y, m, out));
    return out;
  }
};

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
std::string errorOf(const api::Response& r) {
  std::string e;
  records::fieldString(r.body, "error", e);
  return e;
}
}  // namespace

TEST(ExpenseApi, CreateReturnsTheExpenseWithItsStableId) {
  Fixture f;
  const auto r = api::create(f.log, R"({"amount":25000,"cat":" Food ","note":"lunch"})", kCtx, 7);
  ASSERT_EQ(r.status, 201) << r.body;
  std::string id, cat, note, cur, day;
  int64_t amount = 0;
  ASSERT_TRUE(records::fieldString(r.body, "id", id));
  EXPECT_TRUE(records::isValidId(id));
  EXPECT_TRUE(records::fieldInt(r.body, "amount", amount));
  EXPECT_EQ(amount, 25000);
  EXPECT_TRUE(records::fieldString(r.body, "cat", cat));
  EXPECT_EQ(cat, "Food");
  EXPECT_TRUE(records::fieldString(r.body, "note", note));
  EXPECT_EQ(note, "lunch");
  EXPECT_TRUE(records::fieldString(r.body, "cur", cur));
  EXPECT_EQ(cur, "IDR");
  EXPECT_TRUE(records::fieldString(r.body, "day", day));
  EXPECT_EQ(day, "2026-09-21");
  EXPECT_EQ(f.month(2026, 9).items.size(), 1u);
}

TEST(ExpenseApi, CreateOnAnotherDayLandsInThatMonth) {
  Fixture f;
  const auto r = api::create(f.log, R"({"amount":1000,"cat":"Fun","day":"2026-08-31"})", kCtx, 1);
  ASSERT_EQ(r.status, 201) << r.body;
  EXPECT_TRUE(has(r.body, "\"day\":\"2026-08-31\""));
  EXPECT_EQ(f.month(2026, 8).items.size(), 1u);
  EXPECT_TRUE(f.month(2026, 9).items.empty());
}

TEST(ExpenseApi, EachBadFieldGets400AndNothingIsSaved) {
  Fixture f;
  struct Case {
    const char* body;
    const char* code;
  };
  const Case cases[] = {
      {R"({"cat":"Food"})", "bad_amount"},
      {R"({"amount":0,"cat":"Food"})", "bad_amount"},
      {R"({"amount":1000000000,"cat":"Food"})", "bad_amount"},
      {R"({"amount":-5,"cat":"Food"})", "bad_amount"},
      {R"({"amount":"25000","cat":"Food"})", "bad_amount"},
      {R"({"amount":12.5,"cat":"Food"})", "bad_amount"},
      {R"({"amount":100})", "bad_cat"},
      {R"({"amount":100,"cat":"   "})", "bad_cat"},
      {R"({"amount":100,"cat":5})", "bad_cat"},
      {R"({"amount":100,"cat":"abcdefghijklmnopqrstuvwxy"})", "bad_cat"},  // 25 bytes
      {R"({"amount":100,"cat":"Food","note":5})", "bad_note"},
      {R"({"amount":100,"cat":"Food","note":"01234567890123456789012345678901234567890123456789012345678901234567890123456789X"})",
       "bad_note"},  // 81 bytes
      {R"({"amount":100,"cat":"Food","day":"yesterday"})", "bad_day"},
      {R"({"amount":100,"cat":"Food","day":"2026-09-22"})", "bad_day"},  // tomorrow
      {R"({"amount":100,"cat":"Food","day":"2025-09-20"})", "bad_day"},  // over 12 months back
      {R"({"amount":100,"cat":"Food","day":20260921})", "bad_day"},
      {"not json", "bad_json"},
  };
  for (const Case& c : cases) {
    const auto r = api::create(f.log, c.body, kCtx, 1);
    EXPECT_EQ(r.status, 400) << c.body << " -> " << r.body;
    EXPECT_EQ(errorOf(r), c.code) << c.body;
  }
  EXPECT_TRUE(f.io.files.empty());
}

TEST(ExpenseApi, LimitsAreAccepted) {
  Fixture f;
  EXPECT_EQ(api::create(f.log, R"({"amount":1,"cat":"Food"})", kCtx, 1).status, 201);
  EXPECT_EQ(api::create(f.log, R"({"amount":999999999,"cat":"Food","day":"2025-09-21"})", kCtx, 2).status, 201);
  EXPECT_EQ(api::create(f.log, R"({"amount":5,"cat":"abcdefghijklmnopqrstuvwx"})", kCtx, 3).status, 201);
}

TEST(ExpenseApi, NothingSavesWhileTheClockIsUnset) {
  Fixture f;
  const auto r = api::create(f.log, R"({"amount":100,"cat":"Food"})", tasks::DayContext{}, 1);
  EXPECT_EQ(r.status, 409);
  EXPECT_EQ(errorOf(r), "no_clock");
  EXPECT_TRUE(f.io.files.empty());
  const std::string id = f.created(R"({"amount":100,"cat":"Food"})");
  const auto u = api::update(f.log, 2026, 9, id, R"({"amount":200})", tasks::DayContext{});
  EXPECT_EQ(u.status, 409);
  EXPECT_EQ(errorOf(u), "no_clock");
  EXPECT_EQ(api::remove(f.log, 2026, 9, id, 0, tasks::DayContext{}).status, 409);
  EXPECT_EQ(f.month(2026, 9).items[0].amount, 100);
}

TEST(ExpenseApi, ListsOneMonthWithItsTotal) {
  Fixture f;
  f.created(R"({"amount":1000,"cat":"Food"})", 1);
  f.created(R"({"amount":2500,"cat":"Bills","note":"power"})", 2);
  f.created(R"({"amount":9000,"cat":"Fun","day":"2026-08-30"})", 3);
  std::string out;
  api::listJson(
      f.month(2026, 9), [](void* context, std::string_view p) { static_cast<std::string*>(context)->append(p); }, &out);
  EXPECT_TRUE(has(out, "\"month\":\"2026-09\""));
  EXPECT_TRUE(has(out, "\"total\":3500"));
  EXPECT_TRUE(has(out, "\"cat\":\"Bills\""));
  EXPECT_FALSE(has(out, "Fun"));
  EXPECT_EQ(out.front(), '{');
  EXPECT_EQ(out.back(), '}');
}

TEST(ExpenseApi, ParseMonthTakesYyyyMm) {
  int y = 0, m = 0;
  EXPECT_TRUE(api::parseMonth("2026-09", y, m));
  EXPECT_EQ(y, 2026);
  EXPECT_EQ(m, 9);
  EXPECT_FALSE(api::parseMonth("2026-13", y, m));
  EXPECT_FALSE(api::parseMonth("2026-9", y, m));
  EXPECT_FALSE(api::parseMonth("", y, m));
  EXPECT_FALSE(api::parseMonth("2026-09-01", y, m));
}

TEST(ExpenseApi, UpdateChangesEveryField) {
  Fixture f;
  const std::string id = f.created(R"({"amount":1000,"cat":"Food","note":"a"})");
  const auto r =
      api::update(f.log, 2026, 9, id, R"({"amount":2000,"cat":"Bills","note":"b","day":"2026-09-20"})", kCtx);
  ASSERT_EQ(r.status, 200) << r.body;
  const MonthExpenses m = f.month(2026, 9);
  ASSERT_EQ(m.items.size(), 1u);
  EXPECT_EQ(m.items[0].amount, 2000);
  EXPECT_EQ(std::string(m.items[0].category.c_str()), "Bills");
  EXPECT_EQ(std::string(m.items[0].note.c_str()), "b");
  EXPECT_TRUE(has(r.body, "\"day\":\"2026-09-20\""));
  // An empty note clears it.
  EXPECT_EQ(api::update(f.log, 2026, 9, id, R"({"note":""})", kCtx).status, 200);
  EXPECT_TRUE(f.month(2026, 9).items[0].note.empty());
}

TEST(ExpenseApi, CreateReportsTheDayItWasSavedOn) {
  Fixture f;
  api::SavedDay saved{1, 2};
  ASSERT_EQ(api::create(f.log, R"({"amount":1000,"cat":"Food","day":"2026-09-10"})", kCtx, 1, &saved).status, 201);
  EXPECT_EQ(saved.day, tasks::dayOfCivil(2026, 9, 10));
  EXPECT_EQ(saved.previousDay, saved.day);
  ASSERT_EQ(api::create(f.log, R"({"amount":1000,"cat":"Food"})", kCtx, 2, &saved).status, 201);
  EXPECT_EQ(saved.day, kCtx.today);
  saved = {1, 2};
  ASSERT_EQ(api::create(f.log, R"({"amount":0,"cat":"Food"})", kCtx, 3, &saved).status, 400);
  EXPECT_EQ(saved.day, 1);  // nothing saved: untouched
}

TEST(ExpenseApi, UpdateReportsTheDayBeforeAndAfter) {
  Fixture f;
  const std::string id = f.created(R"({"amount":1000,"cat":"Food","day":"2026-09-10"})");
  const int64_t tenth = tasks::dayOfCivil(2026, 9, 10);
  api::SavedDay saved;
  // A "day" equal to the stored one is no move.
  ASSERT_EQ(api::update(f.log, 2026, 9, id, R"({"day":"2026-09-10","amount":5})", kCtx, &saved).status, 200);
  EXPECT_EQ(saved.day, tenth);
  EXPECT_EQ(saved.previousDay, tenth);
  ASSERT_EQ(api::update(f.log, 2026, 9, id, R"({"day":"2026-09-11"})", kCtx, &saved).status, 200);
  EXPECT_EQ(saved.day, tenth + 1);
  EXPECT_EQ(saved.previousDay, tenth);
  ASSERT_EQ(api::update(f.log, 2026, 9, id, R"({"note":"x"})", kCtx, &saved).status, 200);
  EXPECT_EQ(saved.day, tenth + 1);  // an edit with no "day" stays where it was
  EXPECT_EQ(saved.previousDay, tenth + 1);
  saved = {1, 2};
  ASSERT_EQ(api::update(f.log, 2026, 9, id, R"({"amount":0})", kCtx, &saved).status, 400);
  EXPECT_EQ(saved.day, 1);
}

TEST(ExpenseApi, UpdateMovesToAnotherMonthKeepingTheId) {
  Fixture f;
  const std::string id = f.created(R"({"amount":1000,"cat":"Food"})");
  const auto r = api::update(f.log, 2026, 9, id, R"({"day":"2026-08-31"})", kCtx);
  ASSERT_EQ(r.status, 200) << r.body;
  std::string gotId;
  records::fieldString(r.body, "id", gotId);
  EXPECT_EQ(gotId, id);
  EXPECT_TRUE(f.month(2026, 9).items.empty());
  const MonthExpenses aug = f.month(2026, 8);
  ASSERT_EQ(aug.items.size(), 1u);
  EXPECT_EQ(std::string(aug.items[0].id), id);
  // The old month no longer finds it.
  EXPECT_EQ(api::update(f.log, 2026, 9, id, R"({"amount":5})", kCtx).status, 404);
}

TEST(ExpenseApi, BadUpdatesGet400AndChangeNothing) {
  Fixture f;
  const std::string id = f.created(R"({"amount":1000,"cat":"Food"})");
  const char* bodies[] = {R"({"amount":0})",         R"({"amount":1000000000})",
                          R"({"cat":""})",           R"({"cat":"abcdefghijklmnopqrstuvwxy"})",
                          R"({"note":false})",       R"({"day":"2027-01-01"})",
                          R"({"day":"2020-01-01"})", R"({"day":"nope"})"};
  for (const char* b : bodies) EXPECT_EQ(api::update(f.log, 2026, 9, id, b, kCtx).status, 400) << b;
  const auto none = api::update(f.log, 2026, 9, id, R"({})", kCtx);
  EXPECT_EQ(none.status, 400);
  EXPECT_EQ(errorOf(none), "no_changes");
  EXPECT_EQ(api::update(f.log, 2026, 9, id, R"({"amount":5,"u":"x"})", kCtx).status, 400);
  const MonthExpenses m = f.month(2026, 9);
  ASSERT_EQ(m.items.size(), 1u);
  EXPECT_EQ(m.items[0].amount, 1000);
  EXPECT_EQ(m.items[0].rev, 1u);
}

TEST(ExpenseApi, UpdateOfAnUnknownIdIs404) {
  Fixture f;
  f.created(R"({"amount":1000,"cat":"Food"})");
  EXPECT_EQ(api::update(f.log, 2026, 9, "0000000000000000", R"({"amount":5})", kCtx).status, 404);
  EXPECT_EQ(api::remove(f.log, 2026, 9, "0000000000000000", 0, kCtx).status, 404);
}

TEST(ExpenseApi, LastWriteWinsByUpdatedTime) {
  Fixture f;
  const std::string id = f.created(R"({"amount":1000,"cat":"Food"})");
  EXPECT_EQ(api::update(f.log, 2026, 9, id, R"({"amount":2000,"u":1790000100})", kCtx).status, 200);
  const auto stale = api::update(f.log, 2026, 9, id, R"({"amount":3000,"u":1790000050})", kCtx);
  EXPECT_EQ(stale.status, 409);
  EXPECT_EQ(errorOf(stale), "stale");
  EXPECT_TRUE(has(stale.body, "\"amount\":2000"));
  EXPECT_EQ(f.month(2026, 9).items[0].amount, 2000);
  // Same time and later times win.
  EXPECT_EQ(api::update(f.log, 2026, 9, id, R"({"amount":4000,"u":1790000100})", kCtx).status, 200);
  EXPECT_EQ(api::update(f.log, 2026, 9, id, R"({"amount":5000,"u":1790000200})", kCtx).status, 200);
  EXPECT_EQ(f.month(2026, 9).items[0].amount, 5000);
  EXPECT_EQ(f.month(2026, 9).items[0].updated, 1790000200);
  // Delete follows the same rule.
  EXPECT_EQ(api::remove(f.log, 2026, 9, id, 1790000150, kCtx).status, 409);
  EXPECT_EQ(f.month(2026, 9).items.size(), 1u);
  EXPECT_EQ(api::remove(f.log, 2026, 9, id, 1790000300, kCtx).status, 200);
  EXPECT_TRUE(f.month(2026, 9).items.empty());
}

TEST(ExpenseApi, DeleteRemovesTheExpenseAndAnswersItsId) {
  Fixture f;
  const std::string id = f.created(R"({"amount":1000,"cat":"Food"})");
  const std::string other = f.created(R"({"amount":2000,"cat":"Fun"})", 2);
  const auto r = api::remove(f.log, 2026, 9, id, 0, kCtx);
  EXPECT_EQ(r.status, 200);
  EXPECT_TRUE(has(r.body, "\"deleted\":true"));
  EXPECT_TRUE(has(r.body, id));
  const MonthExpenses m = f.month(2026, 9);
  ASSERT_EQ(m.items.size(), 1u);
  EXPECT_EQ(std::string(m.items[0].id), other);
  EXPECT_EQ(api::remove(f.log, 2026, 9, id, 0, kCtx).status, 404);
  EXPECT_EQ(api::remove(f.log, 2026, 9, other, -3, kCtx).status, 400);
}

TEST(ExpenseApi, CreateUsesTheSelectedCurrencyAndDescribesIt) {
  Fixture f;
  const auto r = api::create(f.log, R"({"amount":450,"cat":"Food"})", kCtx, 1, nullptr, "USD");
  ASSERT_EQ(r.status, 201) << r.body;
  EXPECT_TRUE(has(r.body, "\"amount\":450,\"cur\":\"USD\",\"fmt\":{\"code\":\"USD\",\"symbol\":\"$\""));
  EXPECT_TRUE(has(r.body, "\"decimals\":2"));
  EXPECT_STREQ(f.month(2026, 9).items[0].cur, "USD");
}

TEST(ExpenseApi, ACurIsAcceptedWhenInTheTableAndRefusedOtherwise) {
  Fixture f;
  const auto eur = api::create(f.log, R"({"amount":100,"cat":"Food","cur":"EUR"})", kCtx, 1, nullptr, "USD");
  ASSERT_EQ(eur.status, 201) << eur.body;
  EXPECT_TRUE(has(eur.body, "\"cur\":\"EUR\""));
  for (const char* body : {R"({"amount":1,"cat":"F","cur":"XYZ"})", R"({"amount":1,"cat":"F","cur":"usd"})",
                           R"({"amount":1,"cat":"F","cur":5})", R"({"amount":1,"cat":"F","cur":""})"}) {
    const auto r = api::create(f.log, body, kCtx, 2);
    EXPECT_EQ(r.status, 400) << body;
    EXPECT_EQ(errorOf(r), "bad_cur") << body;
  }
  EXPECT_EQ(f.month(2026, 9).items.size(), 1u);
}

TEST(ExpenseApi, AnUpdateKeepsTheRecordsCurrency) {
  Fixture f;
  const auto made = api::create(f.log, R"({"amount":450,"cat":"Food"})", kCtx, 1, nullptr, "USD");
  std::string id;
  records::fieldString(made.body, "id", id);
  const auto u = api::update(f.log, 2026, 9, id, R"({"amount":500,"cur":"EUR"})", ctxAt(kNow + 5));
  ASSERT_EQ(u.status, 200) << u.body;
  EXPECT_TRUE(has(u.body, "\"amount\":500,\"cur\":\"USD\""));
}

TEST(ExpenseApi, ARecordInAnUnknownCurrencyIsDescribedWithItsCode) {
  Fixture f;
  ASSERT_EQ(f.log.add(kCtx, 1234, "Food", "", 1, std::nullopt, nullptr, "XYZ"), ExpenseLog::Result::Ok);
  const std::string json = api::expenseJson(f.month(2026, 9).items[0]);
  EXPECT_TRUE(has(json, "\"cur\":\"XYZ\",\"fmt\":{\"code\":\"XYZ\",\"symbol\":\"XYZ\""));
  EXPECT_TRUE(has(json, "\"decimals\":0"));
}

TEST(ExpenseApi, TheListTotalsOnlyTheSelectedCurrencyAndCountsTheRest) {
  Fixture f;
  f.created(R"({"amount":1000,"cat":"Food"})", 1);
  api::create(f.log, R"({"amount":450,"cat":"Food","cur":"USD"})", kCtx, 2);
  api::create(f.log, R"({"amount":50,"cat":"Food","cur":"USD"})", kCtx, 3);
  auto list = [&](const char* cur) {
    std::string out;
    api::listJson(
        f.month(2026, 9), [](void* context, std::string_view p) { static_cast<std::string*>(context)->append(p); },
        &out, cur);
    return out;
  };
  const std::string usd = list("USD");
  EXPECT_TRUE(has(usd, "\"currency\":{\"code\":\"USD\""));
  EXPECT_TRUE(has(usd, "\"total\":500,\"other\":1,\"expenses\":["));
  const std::string idr = list("IDR");
  EXPECT_TRUE(has(idr, "\"total\":1000,\"other\":2,"));
  EXPECT_TRUE(has(list("EUR"), "\"total\":0,\"other\":3,"));
}

TEST(ExpenseApi, EditingAnExpenseInAnUnknownCurrencyKeepsItAndTakesMinorUnits) {
  Fixture f;
  // A record from newer firmware or another table: "XYZ" is kept, edits only change the amount.
  const std::string id = f.created(R"({"amount":1234,"cat":"Food"})");
  std::string& file = f.io.files["/.flyleaf/expenses/2026-09.jsonl"];
  const size_t at = file.find("\"cur\":\"IDR\"");
  ASSERT_NE(at, std::string::npos) << file;
  file.replace(at, 11, "\"cur\":\"XYZ\"");
  const auto u = api::update(f.log, 2026, 9, id, R"({"amount":99})", ctxAt(kNow + 5));
  ASSERT_EQ(u.status, 200) << u.body;
  EXPECT_TRUE(has(u.body, "\"amount\":99,\"cur\":\"XYZ\""));
  const auto bad = api::update(f.log, 2026, 9, id, R"({"amount":12.5})", ctxAt(kNow + 6));
  EXPECT_EQ(errorOf(bad), "bad_amount");
  EXPECT_TRUE(has(bad.body, "whole number"));
}
