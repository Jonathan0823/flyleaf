#include "ExpensePaging.h"

#include <algorithm>

namespace expenses {

int rowsPerPage(const int count, const int room, const int rowH, const int lineH) {
  if (count <= 0 || rowH <= 0 || room < rowH) return 0;
  if (count * rowH <= room) return count;
  return std::max(1, (room - lineH) / rowH);
}

ExpensePage pageAt(const int count, const int perPage, const int firstRow) {
  ExpensePage page;
  if (perPage <= 0 || count <= 0) return page;
  page.paged = count > perPage;
  const int row = std::clamp(firstRow, 0, count - 1);
  page.first = row / perPage * perPage;
  page.shown = std::min(perPage, count - page.first);
  return page;
}

ExpensePage stepPage(const int count, const int perPage, const int firstRow, const int delta, const bool wrap) {
  if (perPage <= 0 || count <= 0) return pageAt(count, perPage, 0);
  const int pages = (count + perPage - 1) / perPage;
  const int current = pageAt(count, perPage, firstRow).first / perPage;
  int target = current + delta;
  if (wrap)
    target = ((target % pages) + pages) % pages;
  else
    target = std::clamp(target, 0, pages - 1);
  return pageAt(count, perPage, target * perPage);
}

PagingLine pagingLine(const ExpensePage& page, const bool moreFolds) {
  if (!page.paged) return PagingLine::None;
  return (moreFolds && page.first == 0) ? PagingLine::More : PagingLine::Position;
}

}  // namespace expenses
