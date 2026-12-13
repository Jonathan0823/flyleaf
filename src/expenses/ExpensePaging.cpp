#include "ExpensePaging.h"

#include <algorithm>

namespace expenses {

int rowsPerPage(const int count, const int fit) {
  if (fit <= 0 || count <= 0) return 0;
  if (count <= fit) return count;
  return fit > 1 ? fit - 1 : fit;
}

ExpensePage pageAt(const int count, const int fit, const int firstRow) {
  ExpensePage page;
  const int perPage = rowsPerPage(count, fit);
  if (perPage <= 0) return page;
  page.paged = count > fit;
  const int row = std::clamp(firstRow, 0, count - 1);
  page.first = row / perPage * perPage;
  page.shown = std::min(perPage, count - page.first);
  return page;
}

ExpensePage stepPage(const int count, const int fit, const int firstRow, const int delta, const bool wrap) {
  const int perPage = rowsPerPage(count, fit);
  if (perPage <= 0) return pageAt(count, fit, 0);
  const int pages = (count + perPage - 1) / perPage;
  const int current = pageAt(count, fit, firstRow).first / perPage;
  int target = current + delta;
  if (wrap)
    target = ((target % pages) + pages) % pages;
  else
    target = std::clamp(target, 0, pages - 1);
  return pageAt(count, fit, target * perPage);
}

bool showsPosition(const ExpensePage& page) { return page.paged && page.first > 0; }

}  // namespace expenses
