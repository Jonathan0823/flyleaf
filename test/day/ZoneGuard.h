#pragma once

#include <gtest/gtest.h>

#include <cstdlib>
#include <ctime>
#include <memory>
#include <string>

// Sets the process time zone for one scope and puts the old one back.
class ZoneGuard {
 public:
  explicit ZoneGuard(const char* posixTz) {
    const char* old = getenv("TZ");
    hadOld = old != nullptr;
    if (hadOld) previous = old;
    setenv("TZ", posixTz, 1);
    tzset();
  }
  ~ZoneGuard() {
    if (hadOld) {
      setenv("TZ", previous.c_str(), 1);
    } else {
      unsetenv("TZ");
    }
    tzset();
  }
  ZoneGuard(const ZoneGuard&) = delete;
  ZoneGuard& operator=(const ZoneGuard&) = delete;

 private:
  bool hadOld = false;
  std::string previous;
};

// Registered once per test binary that needs UTC Days: the host's own zone must not leak into the rules.
class UtcZoneEnvironment : public ::testing::Environment {
 public:
  void SetUp() override { zone = std::make_unique<ZoneGuard>("UTC0"); }
  void TearDown() override { zone.reset(); }

 private:
  std::unique_ptr<ZoneGuard> zone;
};
