#include <gtest/gtest.h>

#include "TtfVariantLru.h"

using ttfshare::VariantLru;

TEST(TtfVariantLru, AddingBelowCapacityEvictsNothing) {
  VariantLru lru(2);
  int evicted = -1;
  EXPECT_FALSE(lru.add(10, evicted));
  EXPECT_FALSE(lru.add(11, evicted));
  EXPECT_EQ(lru.size(), 2u);
}

TEST(TtfVariantLru, FullSetEvictsLeastRecentlyAdded) {
  VariantLru lru(2);
  int evicted = -1;
  lru.add(10, evicted);
  lru.add(11, evicted);
  EXPECT_TRUE(lru.add(12, evicted));
  EXPECT_EQ(evicted, 10);
  EXPECT_FALSE(lru.contains(10));
  EXPECT_TRUE(lru.contains(12));
}

TEST(TtfVariantLru, TouchProtectsFromEviction) {
  VariantLru lru(2);
  int evicted = -1;
  lru.add(10, evicted);
  lru.add(11, evicted);
  EXPECT_TRUE(lru.touch(10));
  EXPECT_TRUE(lru.add(12, evicted));
  EXPECT_EQ(evicted, 11);
}

TEST(TtfVariantLru, TouchOfUnknownIdIsFalse) {
  VariantLru lru(2);
  EXPECT_FALSE(lru.touch(99));
}

TEST(TtfVariantLru, ClearForgetsEverything) {
  VariantLru lru(2);
  int evicted = -1;
  lru.add(10, evicted);
  lru.clear();
  EXPECT_EQ(lru.size(), 0u);
  EXPECT_FALSE(lru.contains(10));
}

TEST(TtfVariantLru, EvictOldestIsNoopUntilFull) {
  VariantLru lru(2);
  int evicted = -1;
  lru.add(10, evicted);
  EXPECT_FALSE(lru.evictOldestIfFull(evicted));
  EXPECT_EQ(lru.size(), 1u);
}

TEST(TtfVariantLru, EvictOldestIfFullMakesRoomBeforeAdd) {
  VariantLru lru(2);
  int evicted = -1;
  lru.add(10, evicted);
  lru.add(11, evicted);
  EXPECT_TRUE(lru.touch(10));
  EXPECT_TRUE(lru.evictOldestIfFull(evicted));
  EXPECT_EQ(evicted, 11);
  EXPECT_EQ(lru.size(), 1u);
  EXPECT_FALSE(lru.add(12, evicted));  // room was already made
  EXPECT_EQ(lru.size(), 2u);
}
