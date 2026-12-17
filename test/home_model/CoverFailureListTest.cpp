#include <gtest/gtest.h>

#include "home/CoverFailureList.h"

using homemodel::CoverFailureList;

TEST(CoverFailureListTest, StartsEmpty) {
  CoverFailureList list;
  EXPECT_FALSE(list.contains("/books/a.epub"));
}

TEST(CoverFailureListTest, RemembersAddedPathsExactly) {
  CoverFailureList list;
  list.add("/books/a.epub");
  EXPECT_TRUE(list.contains("/books/a.epub"));
  EXPECT_FALSE(list.contains("/books/b.epub"));
  EXPECT_FALSE(list.contains("/books/a.epub2"));
}

TEST(CoverFailureListTest, AddingTwiceKeepsOneEntry) {
  CoverFailureList list;
  list.add("/a.txt");
  list.add("/a.txt");
  EXPECT_EQ(list.size(), 1u);
}

TEST(CoverFailureListTest, DropsTheOldestWhenFull) {
  CoverFailureList list;
  for (size_t i = 0; i < CoverFailureList::MAX_ENTRIES + 1; ++i) list.add("/book" + std::to_string(i));
  EXPECT_EQ(list.size(), CoverFailureList::MAX_ENTRIES);
  EXPECT_FALSE(list.contains("/book0"));
  EXPECT_TRUE(list.contains("/book1"));
  EXPECT_TRUE(list.contains("/book" + std::to_string(CoverFailureList::MAX_ENTRIES)));
}
