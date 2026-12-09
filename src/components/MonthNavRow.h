#pragma once

#include <GfxRenderer.h>

#include <cstddef>

// Drawing helpers shared by the month screens (Expenses, Expense Summary, Habit detail): a comma separated
// translation item, centered text, and the "<  December 2026  >" row with its hit-testing.
namespace monthnav {

// The `index`-th item (0-based) of a comma separated translation, copied into `out`.
void listItem(const char* csv, int index, char* out, size_t outSize);

void drawCentered(const GfxRenderer& renderer, int fontId, int x, int y, int w, int h, const char* text, bool black,
                  EpdFontFamily::Style style);

// Where the month row sits: the content's left edge and width, the row's top and height, and each arrow's width.
struct Row {
  int left = 0;
  int width = 0;
  int y = 0;
  int height = 0;
  int arrowW = 0;
};

// Draws "<", the month name and year (STR_HABITS_MONTHS) and ">". `showNext` false hides the right arrow (no
// month after this one); `rounded` picks rounded or square arrow boxes.
void draw(const GfxRenderer& renderer, const Row& row, int year, int month, bool showNext, bool rounded);

// True when (x, y) is in the row; `delta` is then -1 on the left arrow, +1 on the right one, else 0.
bool hit(const Row& row, int x, int y, int& delta);

}  // namespace monthnav
