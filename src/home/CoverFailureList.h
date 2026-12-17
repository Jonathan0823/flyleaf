#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Books whose cover can never be made (no cover, unreadable). Home consults it so such a book is not retried, and the
// Loading popup not shown, on every visit. Bounded: the oldest entry is dropped when full. No firmware headers.
namespace homemodel {

class CoverFailureList {
 public:
  static constexpr size_t MAX_ENTRIES = 64;

  CoverFailureList() { paths.reserve(MAX_ENTRIES); }

  bool contains(std::string_view path) const;
  void add(std::string_view path);
  size_t size() const { return paths.size(); }

 private:
  std::vector<std::string> paths;
};

}  // namespace homemodel
