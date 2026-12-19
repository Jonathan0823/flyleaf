#pragma once

#include <I18n.h>

#include <string>
#include <string_view>

#include "CategoryList.h"

namespace expenses {

// Gives a CategoryList the device language's names for the seed and for Other. Call before load().
inline void applyCategoryLabels(CategoryList& list) {
  const char* const seed[CategoryList::kSeedCount] = {tr(STR_EXPENSES_CAT_FOOD),     tr(STR_EXPENSES_CAT_TRANSPORT),
                                                      tr(STR_EXPENSES_CAT_SHOPPING), tr(STR_EXPENSES_CAT_BILLS),
                                                      tr(STR_EXPENSES_CAT_HEALTH),   tr(STR_EXPENSES_CAT_FUN)};
  list.setLabels(seed, tr(STR_EXPENSES_CAT_OTHER));
}

// The name to show for a stored Category: Other is stored as kOtherCategory but shown in the device language.
inline std::string displayCategory(const std::string_view stored) {
  if (stored == kOtherCategory) return tr(STR_EXPENSES_CAT_OTHER);
  return std::string(stored);
}

}  // namespace expenses
