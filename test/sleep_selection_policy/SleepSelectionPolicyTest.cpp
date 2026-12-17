#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <vector>

#include "SleepSelectionPolicy.h"

using sleepselection::Choice;
using sleepselection::chooseCandidate;
using sleepselection::ShuffleState;
using sleepselection::ValidityMap;

namespace {

struct Pool {
  std::vector<bool> valid;
  int isValidCalls = 0;
  int validateAllCalls = 0;
  uint32_t rng = 12345;

  explicit Pool(std::vector<bool> v) : valid(std::move(v)) {}

  Choice pick(ShuffleState& st) {
    return chooseCandidate(
        static_cast<uint16_t>(valid.size()), st, 5,
        [this](uint16_t i) {
          ++isValidCalls;
          return static_cast<bool>(valid[i]);
        },
        [this](ValidityMap& m) {
          ++validateAllCalls;
          for (uint32_t i = 0; i < valid.size(); ++i)
            if (valid[i]) m.set(i);
        },
        [this](uint32_t m) {
          rng = rng * 1664525u + 1013904223u;
          return (rng >> 8) % m;
        });
  }
};

}  // namespace

TEST(SleepSelectionPolicy, EmptyPoolFindsNothing) {
  Pool pool({});
  ShuffleState st;
  EXPECT_FALSE(pool.pick(st).found);
}

TEST(SleepSelectionPolicy, ValidPickValidatesOnlyThatCandidate) {
  Pool pool(std::vector<bool>(100, true));
  ShuffleState st;
  const auto c = pool.pick(st);
  ASSERT_TRUE(c.found);
  EXPECT_EQ(pool.isValidCalls, 1);
  EXPECT_EQ(pool.validateAllCalls, 0);
  EXPECT_EQ(st.indexesTotal, 100);
  EXPECT_EQ(st.indexesLeft, 99);
}

TEST(SleepSelectionPolicy, EveryImageShownOncePerCycle) {
  Pool pool(std::vector<bool>(23, true));
  ShuffleState st;
  std::set<uint16_t> seen;
  for (int i = 0; i < 23; ++i) {
    const auto c = pool.pick(st);
    ASSERT_TRUE(c.found);
    EXPECT_TRUE(seen.insert(c.index).second);
  }
  EXPECT_EQ(seen.size(), 23u);
  EXPECT_EQ(st.indexesLeft, 0);
}

TEST(SleepSelectionPolicy, NewCycleDoesNotRepeatTheLastImageImmediately) {
  Pool pool(std::vector<bool>(12, true));
  ShuffleState st;
  uint16_t last = 0;
  for (int i = 0; i < 12; ++i) last = pool.pick(st).index;
  for (int cycle = 0; cycle < 20; ++cycle) {
    const auto c = pool.pick(st);
    ASSERT_TRUE(c.found);
    EXPECT_NE(c.index, last);
    last = c.index;
    for (int i = 1; i < 12; ++i) last = pool.pick(st).index;
  }
}

TEST(SleepSelectionPolicy, InvalidPicksNeverReturnedAndValidOnesCycle) {
  std::vector<bool> v(20, true);
  for (int i : {1, 4, 5, 9, 13, 14, 19}) v[i] = false;
  Pool pool(v);
  ShuffleState st;
  std::set<uint16_t> seen;
  for (int i = 0; i < 400; ++i) {
    const auto c = pool.pick(st);
    ASSERT_TRUE(c.found);
    ASSERT_TRUE(v[c.index]);
    seen.insert(c.index);
  }
  EXPECT_EQ(seen.size(), 13u);
}

TEST(SleepSelectionPolicy, AllInvalidPoolFindsNothing) {
  Pool pool(std::vector<bool>(10, false));
  ShuffleState st;
  EXPECT_FALSE(pool.pick(st).found);
  EXPECT_EQ(pool.validateAllCalls, 1);
}

TEST(SleepSelectionPolicy, SoleValidImageRepeats) {
  std::vector<bool> v(9, false);
  v[6] = true;
  Pool pool(v);
  ShuffleState st;
  for (int i = 0; i < 30; ++i) {
    const auto c = pool.pick(st);
    ASSERT_TRUE(c.found);
    EXPECT_EQ(c.index, 6);
  }
}

TEST(SleepSelectionPolicy, SingleCandidatePool) {
  Pool pool({true});
  ShuffleState st;
  for (int i = 0; i < 3; ++i) {
    const auto c = pool.pick(st);
    ASSERT_TRUE(c.found);
    EXPECT_EQ(c.index, 0);
  }
}

TEST(SleepSelectionPolicy, StateAfterWrapStartsNextCycleOverFullPool) {
  Pool pool(std::vector<bool>(8, true));
  ShuffleState st;
  for (int i = 0; i < 8; ++i) ASSERT_TRUE(pool.pick(st).found);
  ASSERT_EQ(st.indexesLeft, 0);
  std::set<uint16_t> seen;
  for (int i = 0; i < 8; ++i) seen.insert(pool.pick(st).index);
  EXPECT_EQ(seen.size(), 8u);
}

TEST(SleepSelectionPolicy, FailedChoiceKeepsPersistedState) {
  Pool pool(std::vector<bool>(5, false));
  ShuffleState st;
  st.seed = 3;
  st.state = 2;
  st.indexesLeft = 4;
  st.indexesTotal = 5;
  EXPECT_FALSE(pool.pick(st).found);
  EXPECT_EQ(st.indexesLeft, 4);
  EXPECT_EQ(st.state, 2u);
}
