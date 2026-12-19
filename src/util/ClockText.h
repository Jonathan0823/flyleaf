#pragma once

#include <cstddef>

// Clock and date text built from translated pieces. Pure: the caller hands in the translated formats and
// suffixes, so this module has no firmware headers and is host-tested in test/tasks.
namespace clocktext {

// Room for any clock text built here ("12:59 PM", or a longer translated suffix) with its terminator.
constexpr size_t kClockTextBytes = 24;

// 0-23 as 1-12 (0 and 12 both give 12).
inline int hourTo12(const int hour) { return hour % 12 == 0 ? 12 : hour % 12; }

// The Desk Home date: "4 Dec 2027" with a year, "4 Dec" without (the clock may not know the year). The formats take
// day then month name (then year): "%d %s %d" and "%d %s". A translated format with other conversions would be
// undefined behaviour in snprintf, so it falls back to the English layout. A year <= 0 means unknown.
// False (buffer holds the cut text) when the date does not fit.
bool formatDeskDate(char* buf, size_t size, const char* format, const char* formatWithYear, int day,
                    const char* monthName, int year);

// "H:MM" + space + suffix, e.g. "9:05 PM". The suffix may be any length; false, with the buffer untouched or
// empty, when the whole text does not fit (it is never cut). A null suffix counts as empty.
bool format12Hour(char* buf, size_t size, int hour, int minute, const char* suffix);

}  // namespace clocktext
