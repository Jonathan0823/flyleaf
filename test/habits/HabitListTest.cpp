#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "HabitList.h"

using namespace habits;

namespace {
constexpr int64_t kNow = 1'790'000'000;
const char* kPath = "/.flyleaf/habits.jsonl";

struct Fixture {
  FakeRecordIo io;
  HabitList list{io};
  Fixture() { list.load(); }
  std::string add(const std::string& title, uint32_t random = 1, Link link = Link::None, uint32_t amount = 0) {
    std::string id;
    EXPECT_EQ(list.add(title, link, amount, kNow, random, &id), HabitList::Result::Ok);
    return id;
  }
};
}  // namespace

TEST(HabitList, AddsAndReloads) {
  Fixture f;
  const std::string id = f.add("Stretch");
  HabitList again(f.io);
  ASSERT_TRUE(again.load());
  ASSERT_NE(again.find(id), nullptr);
  EXPECT_EQ(again.find(id)->title, "Stretch");
}

TEST(HabitList, KnowsWhetherAnyHabitIsLinkedWithoutAnotherRead) {
  HabitList::forgetLinkedState();
  FakeRecordIo io;
  HabitList list{io};
  EXPECT_FALSE(HabitList::knownNoLinked());  // never loaded: unknown
  ASSERT_TRUE(list.load());
  EXPECT_TRUE(HabitList::knownNoLinked());  // an empty file has nothing linked
  std::string plain;
  ASSERT_EQ(list.add("Stretch", Link::None, 0, kNow, 1, &plain), HabitList::Result::Ok);
  EXPECT_TRUE(HabitList::knownNoLinked());
  std::string linked;
  ASSERT_EQ(list.add("Read", Link::Reading, 10, kNow, 2, &linked), HabitList::Result::Ok);
  EXPECT_FALSE(HabitList::knownNoLinked());
  HabitEdit unlink;
  unlink.setLink = true;
  ASSERT_EQ(list.update(linked, unlink, kNow + 1), HabitList::Result::Ok);
  EXPECT_TRUE(HabitList::knownNoLinked());
  ASSERT_EQ(list.add("Focus", Link::Focus, 2, kNow, 3, &linked), HabitList::Result::Ok);
  EXPECT_FALSE(HabitList::knownNoLinked());
  ASSERT_EQ(list.remove(linked, kNow + 2), HabitList::Result::Ok);
  EXPECT_TRUE(HabitList::knownNoLinked());
  HabitList::forgetLinkedState();
}

TEST(HabitList, RefusesAnEmptyTitleOrBadLink) {
  Fixture f;
  EXPECT_EQ(f.list.add("   ", Link::None, 0, kNow, 1), HabitList::Result::BadTitle);
  EXPECT_EQ(f.list.add("x", Link::Reading, 0, kNow, 1), HabitList::Result::BadLink);
  EXPECT_EQ(f.list.add("x", Link::Focus, 21, kNow, 1), HabitList::Result::BadLink);
  EXPECT_TRUE(f.io.files.empty());
}

TEST(HabitList, TwentyHabitsIsTheCap) {
  Fixture f;
  for (uint32_t i = 0; i < kMaxHabits; ++i) f.add("Habit " + std::to_string(i), i + 1);
  const std::string before = f.io.files[kPath];
  EXPECT_EQ(f.list.add("One too many", Link::None, 0, kNow, 99), HabitList::Result::CapReached);
  EXPECT_EQ(f.io.files[kPath], before);
  EXPECT_EQ(f.list.habits().size(), kMaxHabits);
}

TEST(HabitList, DeletingMakesRoomUnderTheCap) {
  Fixture f;
  std::string first;
  for (uint32_t i = 0; i < kMaxHabits; ++i) {
    const std::string id = f.add("Habit " + std::to_string(i), i + 1);
    if (i == 0) first = id;
  }
  EXPECT_EQ(f.list.remove(first, kNow + 1), HabitList::Result::Ok);
  EXPECT_EQ(f.list.add("Fresh", Link::None, 0, kNow, 99), HabitList::Result::Ok);
  EXPECT_EQ(f.list.habits().size(), kMaxHabits);
}

TEST(HabitList, EditingAtTheCapStillWorks) {
  Fixture f;
  std::string first;
  for (uint32_t i = 0; i < kMaxHabits; ++i) {
    const std::string id = f.add("Habit " + std::to_string(i), i + 1);
    if (i == 0) first = id;
  }
  HabitEdit edit;
  edit.title = "Renamed";
  EXPECT_EQ(f.list.update(first, edit, kNow + 2), HabitList::Result::Ok);
  EXPECT_EQ(f.list.find(first)->title, "Renamed");
}

TEST(HabitList, BestIsSavedOnlyWhenItChanges) {
  Fixture f;
  const std::string id = f.add("x");
  EXPECT_EQ(f.list.setBest(id, 4, kNow + 1), HabitList::Result::Ok);
  const std::string after = f.io.files[kPath];
  EXPECT_EQ(f.list.find(id)->best, 4u);
  EXPECT_EQ(f.list.setBest(id, 4, kNow + 2), HabitList::Result::Ok);
  EXPECT_EQ(f.io.files[kPath], after);
}

TEST(HabitList, ANewerSchemaHabitIsNeverChanged) {
  Fixture f;
  const std::string id = f.add("x");
  std::string text = f.io.files[kPath];
  text.replace(text.find("\"v\":1"), 5, "\"v\":2");
  f.io.files[kPath] = text;
  HabitList list(f.io);
  ASSERT_TRUE(list.load());
  HabitEdit edit;
  edit.title = "y";
  EXPECT_EQ(list.update(id, edit, kNow + 1), HabitList::Result::NewerSchema);
  EXPECT_EQ(list.setBest(id, 3, kNow + 1), HabitList::Result::NewerSchema);
  EXPECT_EQ(list.remove(id, kNow + 1), HabitList::Result::NewerSchema);
  EXPECT_EQ(f.io.files[kPath], text);
}

TEST(HabitList, ALinkedHabitKeepsItsLinkAcrossReload) {
  Fixture f;
  const std::string id = f.add("Read", 1, Link::Reading, 30);
  HabitList again(f.io);
  ASSERT_TRUE(again.load());
  EXPECT_EQ(again.find(id)->link, Link::Reading);
  EXPECT_EQ(again.find(id)->amount, 30u);
}
