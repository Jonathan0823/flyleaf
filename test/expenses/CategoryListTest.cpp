#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>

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

namespace {
constexpr int64_t kNow = 1'790'000'000;
const char* kFile = "/.flyleaf/expense-categories.jsonl";

std::string idOf(const CategoryList& list, const std::string& name) {
  for (size_t i = 0; i < list.names().size(); ++i) {
    if (name == list.names()[i].c_str()) return list.ids()[i].c_str();
  }
  return {};
}
}  // namespace

TEST(CategoryListEdit, AddPutsTheCategoryBeforeOther) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  ASSERT_EQ(list.add(kNow, 100, "  Coffee "), CategoryList::Result::Ok);
  const auto names = namesOf(list);
  ASSERT_EQ(names.size(), 8u);
  EXPECT_EQ(names[6], "Coffee");
  EXPECT_EQ(names.back(), "Other");
  CategoryList again(io);  // saved
  ASSERT_TRUE(again.load(kNow, 8));
  EXPECT_EQ(namesOf(again), names);
}

TEST(CategoryListEdit, AddOrFindUsesTheExistingCategoryAsSpelledInTheList) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  std::string chosen;
  ASSERT_EQ(list.addOrFind(kNow, 100, "  fOOD ", chosen), CategoryList::Result::Ok);
  EXPECT_EQ(chosen, "Food");
  ASSERT_EQ(list.addOrFind(kNow, 100, "other", chosen), CategoryList::Result::Ok);
  EXPECT_EQ(chosen, "Other");
  EXPECT_EQ(list.names().size(), 7u);  // nothing was added
}

TEST(CategoryListEdit, AddOrFindAddsANewNameBeforeOtherAndReportsFailures) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  std::string chosen;
  ASSERT_EQ(list.addOrFind(kNow, 100, " Coffee ", chosen), CategoryList::Result::Ok);
  EXPECT_EQ(chosen, "Coffee");
  EXPECT_EQ(namesOf(list)[6], "Coffee");
  EXPECT_EQ(list.addOrFind(kNow, 101, "   ", chosen), CategoryList::Result::BadName);
  EXPECT_EQ(list.addOrFind(0, 101, "Tea", chosen), CategoryList::Result::NoClock);
  for (uint32_t i = 0; i < 16; ++i) {  // 7 seeded + Coffee + 16 = 24
    ASSERT_EQ(list.addOrFind(kNow, 200 + i, "Extra" + std::to_string(i), chosen), CategoryList::Result::Ok);
  }
  EXPECT_EQ(list.addOrFind(kNow, 300, "OneTooMany", chosen), CategoryList::Result::Cap);
  // A name already there still resolves at the cap.
  ASSERT_EQ(list.addOrFind(kNow, 301, "coffee", chosen), CategoryList::Result::Ok);
  EXPECT_EQ(chosen, "Coffee");
}

TEST(CategoryListEdit, AnIdAlreadyOnTheFileIsNeverReused) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));  // seed ids use randoms 7 to 13
  ASSERT_EQ(list.add(kNow, 7, "Coffee"), CategoryList::Result::Ok);
  ASSERT_EQ(list.names().size(), 8u);
  for (size_t i = 0; i < list.ids().size(); ++i) {
    for (size_t j = i + 1; j < list.ids().size(); ++j)
      EXPECT_NE(std::string(list.ids()[i].c_str()), std::string(list.ids()[j].c_str()));
  }
  EXPECT_EQ(namesOf(list)[0], "Food");  // nothing was replaced
}

TEST(CategoryListEdit, TheCapIsTwentyFourWithOther) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  for (uint32_t i = 0; i < 17; ++i) {  // 7 seeded + 17 = 24
    ASSERT_EQ(list.add(kNow, 100 + i, "Extra" + std::to_string(i)), CategoryList::Result::Ok);
  }
  EXPECT_EQ(list.names().size(), 24u);
  EXPECT_EQ(list.add(kNow, 200, "OneTooMany"), CategoryList::Result::Cap);
  EXPECT_EQ(list.names().size(), 24u);
  // Deleting one makes room again.
  ASSERT_EQ(list.remove(kNow, idOf(list, "Extra0")), CategoryList::Result::Ok);
  EXPECT_EQ(list.add(kNow, 201, "Fits"), CategoryList::Result::Ok);
}

TEST(CategoryListEdit, BadAndDuplicateNamesAreRefused) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  EXPECT_EQ(list.add(kNow, 1, "   "), CategoryList::Result::BadName);
  EXPECT_EQ(list.add(kNow, 1, std::string(25, 'x')), CategoryList::Result::BadName);
  EXPECT_EQ(list.add(kNow, 1, "Tab\there"), CategoryList::Result::BadName);
  EXPECT_EQ(list.add(kNow, 1, "food"), CategoryList::Result::Duplicate);
  EXPECT_EQ(list.add(kNow, 1, "OTHER"), CategoryList::Result::Duplicate);
  EXPECT_EQ(list.rename(kNow, idOf(list, "Fun"), "Bills"), CategoryList::Result::Duplicate);
  EXPECT_EQ(list.names().size(), 7u);
  EXPECT_EQ(list.add(0, 1, "Coffee"), CategoryList::Result::NoClock);
}

TEST(CategoryListEdit, OtherCannotBeRenamedOrDeletedAndStaysLast) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  const std::string other = idOf(list, "Other");
  ASSERT_FALSE(other.empty());
  EXPECT_EQ(list.remove(kNow, other), CategoryList::Result::OtherLocked);
  EXPECT_EQ(list.rename(kNow, other, "Misc"), CategoryList::Result::OtherLocked);
  ASSERT_EQ(list.add(kNow, 5, "Coffee"), CategoryList::Result::Ok);
  EXPECT_EQ(list.names().back().c_str(), std::string("Other"));
}

TEST(CategoryListEdit, OtherIsShownEvenWhenItsRecordIsGone) {
  FakeRecordIo io;
  io.files[kFile] = "{\"id\":\"0123456789ABCDEF\",\"t\":\"expcat\",\"v\":1,\"c\":1,\"u\":1,\"name\":\"Food\"}\n";
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  EXPECT_EQ(namesOf(list), (std::vector<std::string>{"Food", "Other"}));
  EXPECT_EQ(idOf(list, "Other"), "");
  EXPECT_EQ(list.remove(kNow, ""), CategoryList::Result::NotFound);
}

TEST(CategoryListEdit, RenameAndDeleteKeepTheIdAndRestOfTheRecord) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  const std::string fun = idOf(list, "Fun");
  ASSERT_EQ(list.rename(kNow + 5, fun, "Games"), CategoryList::Result::Ok);
  EXPECT_EQ(idOf(list, "Games"), fun);
  EXPECT_EQ(namesOf(list)[5], "Games");
  ASSERT_EQ(list.remove(kNow + 6, fun), CategoryList::Result::Ok);
  EXPECT_EQ(namesOf(list).size(), 6u);
  EXPECT_EQ(list.remove(kNow + 7, fun), CategoryList::Result::NotFound);
  EXPECT_EQ(list.rename(kNow + 7, "NOSUCHID", "X"), CategoryList::Result::NotFound);
}

TEST(CategoryListEdit, RenameMayChangeOnlyTheCaseButNotTakeAnotherName) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  const std::string food = idOf(list, "Food");
  ASSERT_EQ(list.rename(kNow + 1, food, "FOOD"), CategoryList::Result::Ok);
  EXPECT_EQ(namesOf(list)[0], "FOOD");
  EXPECT_EQ(idOf(list, "FOOD"), food);
  EXPECT_EQ(list.rename(kNow + 2, food, "bills"), CategoryList::Result::Duplicate);
  EXPECT_EQ(list.rename(kNow + 2, food, "other"), CategoryList::Result::Duplicate);
  EXPECT_EQ(namesOf(list)[0], "FOOD");
}

TEST(CategoryListEdit, ReorderIsOneSaveAndKeepsOtherLast) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  std::vector<std::string> order;
  for (const char* n : {"Fun", "Health", "Bills", "Shopping", "Transport", "Food"}) order.push_back(idOf(list, n));
  const size_t renamesBefore = io.renameCalls;
  ASSERT_EQ(list.reorder(kNow + 1, order), CategoryList::Result::Ok);
  EXPECT_EQ(io.renameCalls, renamesBefore + 1);
  const std::vector<std::string> expected{"Fun", "Health", "Bills", "Shopping", "Transport", "Food", "Other"};
  EXPECT_EQ(namesOf(list), expected);
  CategoryList again(io);
  ASSERT_TRUE(again.load(kNow + 2, 8));
  EXPECT_EQ(namesOf(again), expected);
  // A Category added afterwards goes before Other, after the reordered ones.
  ASSERT_EQ(again.add(kNow + 3, 9, "Coffee"), CategoryList::Result::Ok);
  EXPECT_EQ(namesOf(again)[6], "Coffee");
}

TEST(CategoryListEdit, ReorderMustNameEveryCategoryExceptOtherOnce) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  std::vector<std::string> order;
  for (const char* n : {"Food", "Transport", "Shopping", "Bills", "Health", "Fun"}) order.push_back(idOf(list, n));
  auto missing = order;
  missing.pop_back();
  EXPECT_EQ(list.reorder(kNow, missing), CategoryList::Result::BadOrder);
  auto twice = order;
  twice[5] = twice[0];
  EXPECT_EQ(list.reorder(kNow, twice), CategoryList::Result::BadOrder);
  auto withOther = missing;
  withOther.push_back(idOf(list, "Other"));
  EXPECT_EQ(list.reorder(kNow, withOther), CategoryList::Result::BadOrder);
  auto unknown = order;
  unknown[2] = "NOSUCHID";
  EXPECT_EQ(list.reorder(kNow, unknown), CategoryList::Result::BadOrder);
  EXPECT_EQ(namesOf(list).front(), "Food");
}
namespace {
std::string catLine(int i, const std::string& name) {
  char id[17];
  snprintf(id, sizeof(id), "%016X", static_cast<unsigned>(0x100 + i));
  return std::string("{\"id\":\"") + id + "\",\"t\":\"expcat\",\"v\":1,\"c\":1,\"u\":1,\"name\":\"" + name + "\"}\n";
}
}  // namespace

TEST(CategoryListEdit, ALowercaseOtherRowIsTreatedAsOtherAndShownOnce) {
  FakeRecordIo io;
  io.files[kFile] = catLine(1, "Food") + catLine(2, "other") + catLine(3, "Fun");
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  EXPECT_EQ(namesOf(list), (std::vector<std::string>{"Food", "Fun", "Other"}));
  EXPECT_EQ(idOf(list, "Other"), "0000000000000102");
}

TEST(CategoryListEdit, AHandEditedFileOverTheCapStillShowsTwentyFourWithOtherLast) {
  FakeRecordIo io;
  std::string file;
  for (int i = 0; i < 25; ++i) {
    file += catLine(i, "C" + std::to_string(i));
    if (i == 5) file += catLine(50, "other");
  }
  io.files[kFile] = file;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 7));
  const auto names = namesOf(list);
  ASSERT_EQ(names.size(), 24u);
  EXPECT_EQ(names.front(), "C0");
  EXPECT_EQ(names.back(), "Other");
  EXPECT_EQ(std::count(names.begin(), names.end(), std::string("Other")), 1);
}

TEST(CategoryListEdit, WhitespaceOnlyNamesAreBadAndNamesAreTrimmedOfAnyWhitespace) {
  EXPECT_TRUE(CategoryList::isBlank(""));
  EXPECT_TRUE(CategoryList::isBlank(" \t\r\n\v\f"));
  EXPECT_FALSE(CategoryList::isBlank(" a "));
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 1));
  EXPECT_EQ(list.add(kNow, 2, "\r\n "), CategoryList::Result::BadName);
  ASSERT_EQ(list.add(kNow, 3, "\n Coffee\r "), CategoryList::Result::Ok);
  EXPECT_EQ(namesOf(list)[list.names().size() - 2], "Coffee");
}

TEST(CategoryListEdit, IsOtherIsTrueOnlyForOtherAndOutOfRange) {
  FakeRecordIo io;
  CategoryList list(io);
  ASSERT_TRUE(list.load(kNow, 1));
  EXPECT_FALSE(list.isOther(0));
  EXPECT_TRUE(list.isOther(list.names().size() - 1));
  EXPECT_TRUE(list.isOther(list.names().size()));
}

namespace {
const char* const kIndonesian[CategoryList::kSeedCount] = {"Makanan", "Transportasi", "Belanja",
                                                           "Tagihan", "Kesehatan",    "Hiburan"};
}

TEST(CategoryListLabels, ANewFileIsSeededInTheDeviceLanguageWithOtherStoredAsOther) {
  FakeRecordIo io;
  {
    CategoryList list(io);
    list.setLabels(kIndonesian, "Lainnya");
    ASSERT_TRUE(list.load(kNow, 7));
    EXPECT_EQ(namesOf(list), (std::vector<std::string>{"Makanan", "Transportasi", "Belanja", "Tagihan", "Kesehatan",
                                                       "Hiburan", "Lainnya"}));
    EXPECT_TRUE(list.isOther(6));
    EXPECT_FALSE(list.isOther(0));
  }
  const std::string& file = io.files[kFile];
  EXPECT_NE(file.find("\"name\":\"Makanan\""), std::string::npos);
  EXPECT_NE(file.find("\"name\":\"Other\""), std::string::npos);
  EXPECT_EQ(file.find("Lainnya"), std::string::npos);
}

TEST(CategoryListLabels, OtherStaysLockedUnderItsLabel) {
  FakeRecordIo io;
  CategoryList list(io);
  list.setLabels(kIndonesian, "Lainnya");
  ASSERT_TRUE(list.load(kNow, 7));
  const std::string other = idOf(list, "Lainnya");
  ASSERT_FALSE(other.empty());
  EXPECT_EQ(list.remove(kNow, other), CategoryList::Result::OtherLocked);
  EXPECT_EQ(list.rename(kNow, other, "Misc"), CategoryList::Result::OtherLocked);
  EXPECT_EQ(list.add(kNow, 9, "lainnya"), CategoryList::Result::Duplicate);
  std::string chosen;
  ASSERT_EQ(list.addOrFind(kNow, 9, "Lainnya", chosen), CategoryList::Result::Ok);
  EXPECT_EQ(chosen, "Other");  // Expenses store the identifier
  ASSERT_EQ(list.addOrFind(kNow, 9, "Other", chosen), CategoryList::Result::Ok);
  EXPECT_EQ(chosen, "Other");
  EXPECT_EQ(list.names().size(), 7u);
}

TEST(CategoryListLabels, AnExistingFileIsNotRenamedByALanguageSwitch) {
  FakeRecordIo io;
  {
    CategoryList english(io);
    ASSERT_TRUE(english.load(kNow, 7));
  }
  const std::string before = io.files[kFile];
  CategoryList list(io);
  list.setLabels(kIndonesian, "Lainnya");
  ASSERT_TRUE(list.load(kNow + 5, 8));
  EXPECT_EQ(io.files[kFile], before);
  EXPECT_EQ(namesOf(list), (std::vector<std::string>{"Food", "Transport", "Shopping", "Bills", "Health", "Fun",
                                                     "Lainnya"}));  // only Other's label follows the language
}

TEST(CategoryListLabels, ATranslationBreakingTheNameRulesKeepsEnglish) {
  FakeRecordIo io;
  CategoryList list(io);
  const char* const labels[CategoryList::kSeedCount] = {
      "Makanan", "Transportasi umum dan lainnya", "  Belanja  ", "", "Bad\x01Name", nullptr};
  list.setLabels(labels, "Lainnya yang terlalu panjang sekali");
  ASSERT_TRUE(list.load(kNow, 7));
  EXPECT_EQ(namesOf(list), (std::vector<std::string>{"Makanan", "Transport", "Belanja", "Bills", "Health", "Fun",
                                                     "Other"}));  // too long, blank, control char and null keep English
}
