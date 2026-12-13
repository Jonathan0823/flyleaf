#pragma once

// How a Day's Expense list is cut into pages (#187), kept apart from drawing so it is host-tested in test/expenses.
// Pure: no firmware headers.
//
// One rule: pages are fixed blocks of `perPage` rows counted from the first, so the last page may be shorter and
// pages never overlap. Each row therefore belongs to exactly one page, and the position line ("7-12 of 14") states
// the rows that page really draws. A list that fits whole (count <= fit) has no pages and no line; otherwise the
// last of the `fit` lines holds the "+N more" / position line and the rows take the rest.
namespace expenses {

struct ExpensePage {
  int first = 0;       // index of the first row drawn
  int shown = 0;       // rows drawn (0 when not even one fits)
  bool paged = false;  // more rows than one page: the "+N more" / position line is drawn below them
};

// Rows per page for a list of `count` rows when `fit` lines fit: all of them when they fit, else one fewer than fit
// (one line goes to the paging line); a single line that fits stays a row.
int rowsPerPage(int count, int fit);

// The page that starts at or contains `firstRow` (any row index; out of range is clamped into the list).
ExpensePage pageAt(int count, int fit, int firstRow);

// The page `delta` pages from the one holding `firstRow`. Without `wrap` it stops at the first and last page; with
// it, a step past the last page goes to the first (and before the first to the last).
ExpensePage stepPage(int count, int fit, int firstRow, int delta, bool wrap);

// True when the position line "first+1-first+shown of count" is drawn instead of "+N more": on every page but the
// first of a paged list.
bool showsPosition(const ExpensePage& page);

}  // namespace expenses
