#include <gtest/gtest.h>

#include <string>

#include "CategoryApi.h"
#include "ExpenseApi.h"
#include "FakeRecordIo.h"
#include "records/JsonLine.h"
#include "tasks/TaskRules.h"

using namespace expenses;
namespace api = expenses::api;

namespace {
constexpr int64_t kNow = 1'790'000'000;

std::string errorOf(const api::Response& r) {
  std::string e;
  records::fieldString(r.body, "error", e);
  return e;
}

struct Fixture {
  FakeRecordIo io;
  CategoryList list{io};
  Fixture() { EXPECT_TRUE(list.load(kNow, 7)); }
  std::string idOf(const std::string& name) {
    for (size_t i = 0; i < list.names().size(); ++i) {
      if (name == list.names()[i].c_str()) return list.ids()[i].c_str();
    }
    return {};
  }
};

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
}  // namespace

TEST(CategoryApi, ListsTheSeedWithOtherLocked) {
  Fixture f;
  const auto r = api::listCategories(f.list);
  EXPECT_EQ(r.status, 200);
  EXPECT_TRUE(has(r.body, "\"max\":24"));
  EXPECT_TRUE(has(r.body, "\"name\":\"Food\",\"locked\":false"));
  EXPECT_TRUE(has(r.body, "\"name\":\"Other\",\"locked\":true}]}"));
}

TEST(CategoryApi, AddAnswers201WithTheList) {
  Fixture f;
  const auto r = api::addCategory(f.list, "{\"name\":\"Coffee\"}", kNow, 5);
  EXPECT_EQ(r.status, 201) << r.body;
  EXPECT_TRUE(has(r.body, "\"name\":\"Coffee\""));
}

TEST(CategoryApi, BadAndDuplicateNamesAreA400) {
  Fixture f;
  EXPECT_EQ(api::addCategory(f.list, "{\"name\":\"\"}", kNow, 5).status, 400);
  EXPECT_EQ(api::addCategory(f.list, "{}", kNow, 5).status, 400);
  EXPECT_EQ(api::addCategory(f.list, "{\"name\":5}", kNow, 5).status, 400);
  EXPECT_EQ(api::addCategory(f.list, "nope", kNow, 5).status, 400);
  const auto tooLong = api::addCategory(f.list, "{\"name\":\"" + std::string(25, 'x') + "\"}", kNow, 5);
  EXPECT_EQ(tooLong.status, 400);
  EXPECT_EQ(errorOf(tooLong), "bad_name");
  const auto dup = api::addCategory(f.list, "{\"name\":\"food\"}", kNow, 5);
  EXPECT_EQ(dup.status, 400);
  EXPECT_EQ(errorOf(dup), "duplicate_name");
  EXPECT_EQ(f.list.names().size(), 7u);
}

TEST(CategoryApi, TheCapOfTwentyFourIsRefused) {
  Fixture f;
  for (int i = 0; i < 17; ++i) {  // 7 seeded + 17 = 24
    EXPECT_EQ(api::addCategory(f.list, "{\"name\":\"Extra" + std::to_string(i) + "\"}", kNow, 1000 + i).status, 201);
  }
  const auto r = api::addCategory(f.list, "{\"name\":\"Nope\"}", kNow, 99);
  EXPECT_EQ(r.status, 409);
  EXPECT_EQ(errorOf(r), "cat_cap");
}

TEST(CategoryApi, OtherCannotBeRenamedOrDeleted) {
  Fixture f;
  const std::string other = f.idOf("Other");
  const auto del = api::deleteCategory(f.list, other, kNow);
  EXPECT_EQ(del.status, 403);
  EXPECT_EQ(errorOf(del), "other_locked");
  EXPECT_EQ(api::renameCategory(f.list, other, "{\"name\":\"Misc\"}", kNow).status, 403);
  EXPECT_EQ(f.list.names().back().c_str(), std::string("Other"));
}

TEST(CategoryApi, UnknownIdIs404AndNoClockIs409) {
  Fixture f;
  EXPECT_EQ(api::deleteCategory(f.list, "NOPE", kNow).status, 404);
  EXPECT_EQ(api::renameCategory(f.list, "NOPE", "{\"name\":\"X\"}", kNow).status, 404);
  const auto r = api::addCategory(f.list, "{\"name\":\"X\"}", 0, 1);
  EXPECT_EQ(r.status, 409);
  EXPECT_EQ(errorOf(r), "no_clock");
}

TEST(CategoryApi, RenameAndDeleteLeaveSavedExpensesAsTheyWere) {
  Fixture f;
  ExpenseLog log(f.io);
  const tasks::DayContext ctx = tasks::makeDayContext(kNow, 7 * 3600);
  const auto saved = api::create(log, "{\"amount\":25000,\"cat\":\"Fun\"}", ctx, 1);
  ASSERT_EQ(saved.status, 201) << saved.body;

  EXPECT_EQ(api::renameCategory(f.list, f.idOf("Fun"), "{\"name\":\"Games\"}", kNow + 1).status, 200);
  EXPECT_EQ(api::deleteCategory(f.list, f.idOf("Games"), kNow + 2).status, 200);
  EXPECT_FALSE(has(api::listCategories(f.list).body, "Fun"));  // gone from the picker

  MonthExpenses month;
  int y = 0, m = 0, dom = 0;
  tasks::civilOfDay(ctx.today, y, m, dom);
  ASSERT_TRUE(log.load(y, m, month));
  ASSERT_EQ(month.items.size(), 1u);
  EXPECT_EQ(std::string(month.items[0].category.c_str()), "Fun");
}

TEST(CategoryApi, ReorderIsOneSave) {
  Fixture f;
  std::string ids = "[";
  bool first = true;
  for (const char* n : {"Fun", "Health", "Bills", "Shopping", "Transport", "Food"}) {
    ids += (first ? "\"" : ",\"") + f.idOf(n) + "\"";
    first = false;
  }
  ids += "]";
  const size_t before = f.io.renameCalls;
  const auto r = api::reorderCategories(f.list, "{\"ids\":" + ids + "}", kNow + 1);
  EXPECT_EQ(r.status, 200) << r.body;
  EXPECT_EQ(f.io.renameCalls, before + 1);
  EXPECT_LT(r.body.find("Fun"), r.body.find("Food"));
  EXPECT_LT(r.body.find("Food"), r.body.find("Other"));
}

TEST(CategoryApi, BadReordersAreA400) {
  Fixture f;
  EXPECT_EQ(errorOf(api::reorderCategories(f.list, "{}", kNow)), "bad_order");
  EXPECT_EQ(errorOf(api::reorderCategories(f.list, "{\"ids\":\"x\"}", kNow)), "bad_order");
  EXPECT_EQ(errorOf(api::reorderCategories(f.list, "{\"ids\":[]}", kNow)), "bad_order");
  EXPECT_EQ(errorOf(api::reorderCategories(f.list, "{\"ids\":[\"A\",]}", kNow)), "bad_order");
  EXPECT_EQ(api::reorderCategories(f.list, "{\"ids\":[\"A\"]}", kNow).status, 400);
  EXPECT_EQ(f.list.names().front().c_str(), std::string("Food"));
}

TEST(CategoryApi, ListsOtherUnderItsLabelStillLocked) {
  FakeRecordIo io;
  CategoryList list(io);
  const char* const seed[CategoryList::kSeedCount] = {"Makanan", "Transportasi", "Belanja",
                                                      "Tagihan", "Kesehatan",    "Hiburan"};
  list.setLabels(seed, "Lainnya");
  ASSERT_TRUE(list.load(1'790'000'000, 7));
  const auto r = api::listCategories(list);
  EXPECT_NE(r.body.find("\"name\":\"Makanan\""), std::string::npos);
  EXPECT_NE(r.body.find("\"name\":\"Lainnya\",\"locked\":true}]}"), std::string::npos);
}
