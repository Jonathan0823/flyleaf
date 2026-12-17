#include <gtest/gtest.h>

#include <cstdint>

#include "DigitalNavScan.h"

namespace {

// Fake board: a pin reads HIGH unless it is listed as held low.
struct Board {
  int8_t lowPin = -100;
  bool readHigh(int8_t pin) const { return pin != lowPin; }
};

constexpr int8_t kUp = 5;
constexpr int8_t kDown = 6;

bool scan(const Board& b, const int8_t* pins, size_t n, bool activeHigh = false) {
  return digitalnav::anyHeld(pins, n, [&](int8_t p) { return b.readHigh(p); }, activeHigh);
}

}  // namespace

TEST(DigitalNavScan, IdleBoardReportsNothing) {
  const int8_t pins[] = {kUp, kDown};
  EXPECT_FALSE(scan(Board{}, pins, 2));
}

TEST(DigitalNavScan, HeldUpIsReported) {
  const int8_t pins[] = {kUp, kDown};
  EXPECT_TRUE(scan(Board{kUp}, pins, 2));
}

TEST(DigitalNavScan, HeldDownIsReported) {
  const int8_t pins[] = {kUp, kDown};
  EXPECT_TRUE(scan(Board{kDown}, pins, 2));
}

TEST(DigitalNavScan, UnassignedPinsAreIgnored) {
  const int8_t pins[] = {digitalnav::kNoPin, digitalnav::kNoPin};
  EXPECT_FALSE(scan(Board{digitalnav::kNoPin}, pins, 2));
}

TEST(DigitalNavScan, NoPinsMeansNotHeld) { EXPECT_FALSE(scan(Board{kUp}, nullptr, 0)); }

TEST(DigitalNavScan, ActiveHighBoardTreatsHighAsPressed) {
  const int8_t pins[] = {kUp, kDown};
  EXPECT_TRUE(scan(Board{}, pins, 2, true));
  EXPECT_FALSE(scan(Board{kUp}, pins, 1, true));
}
