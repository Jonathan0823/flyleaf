#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Books whose cover could not be made this boot. Home consults it so a coverless book is not retried (and the Loading
// popup not shown) on every visit. Small and bounded; the oldest entry is dropped when full. No firmware headers.
namespace homemodel {

class CoverFailureList {
 public:
  static constexpr size_t kMaxEntries = 64;

  bool contains(std::string_view path) const;
  void add(std::string_view path);
  size_t size() const { return paths.size(); }

 private:
  std::vector<std::string> paths;
};

}  // namespace homemodel
