#include <gtest/gtest.h>

#include "TouchEdgeLatch.h"

TEST(TouchEdgeLatch, StartsEmpty) {
  TouchEdgeLatch latch;
  EXPECT_FALSE(latch.consume());
}

TEST(TouchEdgeLatch, SetThenConsumeReturnsTrue) {
  TouchEdgeLatch latch;
  latch.set();
  EXPECT_TRUE(latch.consume());
}

TEST(TouchEdgeLatch, ConsumeAgainReturnsFalse) {
  TouchEdgeLatch latch;
  latch.set();
  EXPECT_TRUE(latch.consume());
  EXPECT_FALSE(latch.consume());
}

TEST(TouchEdgeLatch, TwoEdgesBeforeConsumeCountAsOne) {
  TouchEdgeLatch latch;
  latch.set();
  latch.set();
  EXPECT_TRUE(latch.consume());
  EXPECT_FALSE(latch.consume());
}

TEST(TouchEdgeLatch, EdgeAfterConsumeIsLatchedAgain) {
  TouchEdgeLatch latch;
  latch.set();
  EXPECT_TRUE(latch.consume());
  latch.set();
  EXPECT_TRUE(latch.consume());
}
