#include "RecordId.h"

namespace records {

namespace {
constexpr char kAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
}

std::string makeId(int64_t createdMs, uint32_t random) {
  std::string id(kIdLength, '0');
  uint64_t t = createdMs < 0 ? 0 : static_cast<uint64_t>(createdMs) & ((1ULL << 50) - 1);
  for (int i = 9; i >= 0; i--) {
    id[static_cast<size_t>(i)] = kAlphabet[t & 31];
    t >>= 5;
  }
  uint32_t r = random & ((1U << 30) - 1);
  for (int i = 15; i >= 10; i--) {
    id[static_cast<size_t>(i)] = kAlphabet[r & 31];
    r >>= 5;
  }
  return id;
}

bool isValidId(std::string_view id) {
  if (id.size() != kIdLength) return false;
  for (const char c : id) {
    bool ok = false;
    for (const char a : kAlphabet) {
      if (a != '\0' && a == c) {
        ok = true;
        break;
      }
    }
    if (!ok) return false;
  }
  return true;
}

}  // namespace records
