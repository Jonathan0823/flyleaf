#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

#ifdef ESP_PLATFORM
#include <HalMemory.h>
#include <Logging.h>
#endif

// Allocator for std containers holding Record data. Firmware: HalMemory::allocatePsram
// (never falls back to internal RAM). Host: malloc, with failure injection for tests.
//
// Firmware builds with -fno-exceptions, so a failed allocate() inside a container
// cannot be reported. Callers therefore probe first: canAllocate(bytes) before any
// growth (see reserveFor / assignChecked), and map a false result to OutOfMemory.
// allocate() itself cannot return null (a std allocator must not): when it fails after a probe passed, which
// needs another task to take the PSRAM in between, it logs the size and stops, since nothing else is safe.
namespace records {

namespace psram {

#ifndef ESP_PLATFORM
// Host tests: number of allocations that still succeed; negative = unlimited.
inline long& hostAllocBudget() {
  static long budget = -1;
  return budget;
}
#endif

// Last resort of PsramAllocator::allocate(): a container cannot be told about the failure.
[[noreturn]] inline void failed(size_t bytes) {
#ifdef ESP_PLATFORM
  LOG_ERR("REC", "PSRAM allocation of %zu bytes failed after the probe passed", bytes);
#else
  (void)bytes;
#endif
  std::terminate();
}

inline void* tryAllocate(size_t bytes) {
#ifdef ESP_PLATFORM
  return HalMemory::allocatePsram(bytes).release();
#else
  long& budget = hostAllocBudget();
  if (budget == 0) return nullptr;
  if (budget > 0) budget--;
  return std::malloc(bytes);
#endif
}

inline void release(void* p) {
#ifdef ESP_PLATFORM
  HalMemory::PsramDeleter{}(static_cast<uint8_t*>(p));
#else
  std::free(p);
#endif
}

// True when a block of `bytes` can be allocated now (allocates and frees it).
inline bool canAllocate(size_t bytes) {
#ifndef ESP_PLATFORM
  // Host: a probe doesn't use up the test's allocation budget.
  const long budget = hostAllocBudget();
  if (budget == 0) return false;
#endif
  void* p = tryAllocate(bytes == 0 ? 1 : bytes);
#ifndef ESP_PLATFORM
  hostAllocBudget() = budget;
#endif
  if (!p) return false;
  release(p);
  return true;
}

}  // namespace psram

template <typename T>
struct PsramAllocator {
  using value_type = T;

  PsramAllocator() = default;
  template <typename U>
  // cppcheck-suppress noExplicitConstructor // implicit rebind conversion is required by the Allocator concept
  PsramAllocator(const PsramAllocator<U>&) {}

  static T* allocate(size_t n) {
    void* p = psram::tryAllocate(n * sizeof(T));
    if (!p) psram::failed(n * sizeof(T));  // unreachable when callers probe with canAllocate first
    return static_cast<T*>(p);
  }
  static void deallocate(T* p, size_t) { psram::release(p); }

  template <typename U>
  bool operator==(const PsramAllocator<U>&) const {
    return true;
  }
  template <typename U>
  bool operator!=(const PsramAllocator<U>&) const {
    return false;
  }
};

using PsramString = std::basic_string<char, std::char_traits<char>, PsramAllocator<char>>;
using LineList = std::vector<PsramString, PsramAllocator<PsramString>>;

// Comparisons with std::string so callers and tests can mix the two.
inline bool operator==(const PsramString& a, const std::string& b) {
  return std::string_view(a) == std::string_view(b);
}
inline bool operator==(const std::string& a, const PsramString& b) { return b == a; }
inline bool operator!=(const PsramString& a, const std::string& b) { return !(a == b); }
inline bool operator!=(const std::string& a, const PsramString& b) { return !(b == a); }

// Room for one more element in `v`, reserved exactly. False = out of memory (v unchanged).
template <typename V>
bool reserveOneMore(V& v) {
  if (v.size() < v.capacity()) return true;
  const size_t cap = v.capacity() == 0 ? 4 : v.capacity() * 2;
  if (!psram::canAllocate(cap * sizeof(typename V::value_type))) return false;
  v.reserve(cap);
  return true;
}

// Replaces `s` with `text`. False = out of memory (s unchanged).
inline bool assignChecked(PsramString& s, std::string_view text) {
  // The string grows to max(size, 2 * capacity) when it must reallocate.
  if (text.size() > s.capacity()) {
    const size_t grown = s.capacity() * 2 > text.size() ? s.capacity() * 2 : text.size();
    if (!psram::canAllocate(grown + 1)) return false;
  }
  s.assign(text.data(), text.size());
  return true;
}

}  // namespace records
