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

constexpr int8_t kUnassigned = -1;

bool scan(const Board& b, const int8_t* pins, size_t n) {
  return digitalnav::anyHeld(pins, n, [&](int8_t p) { return b.readHigh(p); });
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
  const int8_t pins[] = {kUnassigned, kUnassigned};
  EXPECT_FALSE(scan(Board{kUnassigned}, pins, 2));
}

TEST(DigitalNavScan, NoPinsMeansNotHeld) { EXPECT_FALSE(scan(Board{kUp}, nullptr, 0)); }
