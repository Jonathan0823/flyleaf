#pragma once

// Pure planner for the reader's idle page prewarm: which page to prepare next, given where the reader is,
// where it just came from and how many pages ahead are already prepared.
namespace prewarm {

inline constexpr int kLookAhead = 5;  // pages prepared ahead of the current one
inline constexpr int kNone = -1;
// previous for a page reached by turning back out of the following section: every page counts as backward.
inline constexpr int kFromNextSection = 1 << 30;

// current: page on screen. previous: page shown before it (-1 when unknown). pageCount: pages in the section.
// aheadDone: pages already prepared in the reading direction. Returns the page to prepare or kNone.
// Backward when the page number went down; a landing on page 0 (chapter jump) counts as forward.
inline int nextPage(int current, int previous, int pageCount, int aheadDone, int lookAhead = kLookAhead) {
  if (current < 0 || current >= pageCount || aheadDone < 0 || aheadDone >= lookAhead) return kNone;
  const bool backward = previous >= 0 && current < previous && current != 0;
  const int target = backward ? current - 1 - aheadDone : current + 1 + aheadDone;
  if (target < 0 || target >= pageCount) return kNone;
  return target;
}

}  // namespace prewarm
