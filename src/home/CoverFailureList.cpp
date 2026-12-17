#include "CoverFailureList.h"

#include <algorithm>

namespace homemodel {

bool CoverFailureList::contains(const std::string_view path) const {
  return std::any_of(paths.begin(), paths.end(), [&](const std::string& p) { return p == path; });
}

void CoverFailureList::add(const std::string_view path) {
  if (contains(path)) return;
  if (paths.size() >= kMaxEntries) paths.erase(paths.begin());
  paths.emplace_back(path);
}

}  // namespace homemodel
