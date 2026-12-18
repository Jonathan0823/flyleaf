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

int pageCount(const int count, const int perPage) {
  if (count <= 0 || perPage <= 0) return 0;
  return (count + perPage - 1) / perPage;
}

int pageOf(const int count, const int perPage, const int index) {
  if (count <= 0 || perPage <= 0) return 0;
  return std::clamp(index, 0, count - 1) / perPage;
}

int stepCategoryFocus(const int tiles, const int perPage, const int footer, const int current, const int delta,
                      const int columns, const int shownFirst) {
  const int stops = tiles + std::max(footer, 0);
  if (stops <= 0) return 0;
  const int from = std::clamp(current, 0, stops - 1);
  const int target = from + delta;
  if (perPage <= 0 || tiles <= perPage) return std::clamp(target, 0, stops - 1);
  if (delta == 1 || delta == -1) return (target + stops) % stops;  // wraps round
  const ExpensePage page = pageAt(tiles, perPage, from < tiles ? from : shownFirst);
  const int last = page.first + page.shown - 1;
  if (from >= tiles) {  // on a footer stop: Up goes back to the page's last tile, Down stays within the footer
    return delta < 0 ? last : std::clamp(target, tiles, stops - 1);
  }
  if (delta > 0) {
    if (target <= last) return target;
    return footer > 0 ? tiles : last;  // below the page's last row: the footer
  }
  return std::max(target, page.first);
}

PagingLine pagingLine(const ExpensePage& page, const bool moreFolds) {
  if (!page.paged) return PagingLine::None;
  return (moreFolds && page.first == 0) ? PagingLine::More : PagingLine::Position;
}

}  // namespace expenses
