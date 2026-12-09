#include <gtest/gtest.h>

#include "CategoryList.h"
#include "FakeRecordIo.h"

using namespace expenses;

namespace {
std::vector<std::string> namesOf(const CategoryList& list) {
  std::vector<std::string> out;
  for (const auto& n : list.names()) out.emplace_back(n.c_str());
  return out;
}
}  // namespace

TEST(CategoryList, ASeedFileIsWrittenOnceWithOtherLast) {
  FakeRecordIo io;
  const std::vector<std::string> expected{"Food", "Transport", "Shopping", "Bills", "Health", "Fun", "Other"};
  {
    CategoryList list(io);
    ASSERT_TRUE(list.load(1'790'000'000, 7));
    EXPECT_EQ(namesOf(list), expected);
  }
  const std::string written = io.files["/.flyleaf/expense-categories.jsonl"];
  ASSERT_FALSE(written.empty());
  CategoryList again(io);
  ASSERT_TRUE(again.load(1'790'000'999, 99));
  EXPECT_EQ(namesOf(again), expected);
  EXPECT_EQ(io.files["/.flyleaf/expense-categories.jsonl"], written);  // not seeded again, no duplicates
}

TEST(CategoryList, ShowsTheCategoriesOnTheFileNotTheSeed) {
  FakeRecordIo io;
  CategoryList first(io);
  ASSERT_TRUE(first.load(1'790'000'000, 7));
  // The web page (a later ticket) edits the file; the device just shows what is there. Other stays last.
  std::string& file = io.files["/.flyleaf/expense-categories.jsonl"];
  file += "{\"id\":\"0123456789ABCDEF\",\"t\":\"expcat\",\"v\":1,\"c\":1,\"u\":1,\"name\":\"Coffee\"}\n";
  CategoryList list(io);
  ASSERT_TRUE(list.load(1'790'000'000, 8));
  const auto names = namesOf(list);
  ASSERT_EQ(names.size(), 8u);
  EXPECT_EQ(names[6], "Coffee");
  EXPECT_EQ(names.back(), "Other");
}

TEST(CategoryList, ReportsAnUnreadableFile) {
  FakeRecordIo io;
  io.failReads = true;
  CategoryList list(io);
  EXPECT_FALSE(list.load(1'790'000'000, 7));
  EXPECT_TRUE(list.names().empty());
}
