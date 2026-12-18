#pragma once

// How a Day's Expense list is cut into pages (#187), kept apart from drawing so it is host-tested in test/expenses.
// Pure: no firmware headers.
//
// One rule: pages are fixed blocks of `perPage` rows counted from the first, so the last page may be shorter and
// pages never overlap. Each row therefore belongs to exactly one page, and the position line ("7-12 of 14") states
// the rows that page really draws. A list that fits whole has no pages and no line; otherwise a paging line of
// `lineH` pixels ("+N more" / position) sits under the rows.
namespace expenses {

struct ExpensePage {
  int first = 0;       // index of the first row drawn
  int shown = 0;       // rows drawn (0 when not even one fits)
  bool paged = false;  // more rows than one page: the paging line is drawn below them
};

enum class PagingLine { None, More, Position };

// Rows per page for `count` rows of `rowH` pixels in `room` pixels: all of them when they fit, else what fits above
// the paging line (`lineH` high); at least one while a row fits at all.
int rowsPerPage(int count, int room, int rowH, int lineH);

// The page that starts at or contains `firstRow` (any row index; out of range is clamped into the list).
ExpensePage pageAt(int count, int perPage, int firstRow);

// The page `delta` pages from the one holding `firstRow`. Without `wrap` it stops at the first and last page; with
// it, a step past the last page goes to the first (and before the first to the last).
ExpensePage stepPage(int count, int perPage, int firstRow, int delta, bool wrap);

// Pages of `count` rows in blocks of `perPage` (0 for no rows or no page size).
int pageCount(int count, int perPage);

// The page (0-based) holding row `index`; out of range is clamped into the list.
int pageOf(int count, int perPage, int index);

// Button focus on the Category step: `tiles` Category tiles in pages of `perPage`, then `footer` stops (More, + Add).
// `current` is a stop (a tile, or tiles + n for a footer stop); `delta` is -1/+1 (Left/Right) or a row step
// (Up/Down, `columns` tiles). One page: the stop is clamped, as it always was. Several pages: Left/Right walk across
// pages in order and wrap round (last stop to first, first to last); Up/Down stay on the page, and from its last row
// they go to the footer. `shownFirst` is the first tile of the page on screen: Up from the footer returns to its last
// tile.
int stepCategoryFocus(int tiles, int perPage, int footer, int current, int delta, int columns, int shownFirst);

// The paging line of a page: none when not paged; "+N more" on the first page when it folds the calendar
// (`moreFolds`); otherwise the position "first+1-first+shown of count".
PagingLine pagingLine(const ExpensePage& page, bool moreFolds);

}  // namespace expenses
