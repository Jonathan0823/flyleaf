#pragma once

#include <cstdint>
#include <string>
#include <string_view>

// Record IDs: 16 characters of Crockford base32 (0-9 A-Z without I L O U), the
// creation time in milliseconds first (10 characters, fixed width) and 30
// random bits last (6 characters). They sort by creation time and don't collide
// across devices or apps. Pure: the caller supplies the time and the random
// bits (firmware: HalClock/time and esp_random()).
namespace records {

constexpr size_t kIdLength = 16;

std::string makeId(int64_t createdMs, uint32_t random);
bool isValidId(std::string_view id);

}  // namespace records
