#include "ExpenseCalendar.h"

#include <algorithm>
#include <cstdio>

#include "tasks/TaskRules.h"

namespace expenses {

void MonthSpend::build(std::span<const Expense> items, const int64_t firstDay, const int length,
                       const std::string_view currency) {
  days_.fill(0);
  others_ = 0;
  length_ = std::clamp(length, 0, static_cast<int>(days_.size()));
  biggest_ = 0;
  biggestDay_ = 0;
  total_ = 0;
  for (const Expense& e : items) {
    const int64_t offset = e.day - firstDay;
    if (offset < 0 || offset >= length_) continue;
    if (std::string_view(e.cur) != currency) {
      ++others_;
      continue;
    }
    days_[static_cast<size_t>(offset)] += e.amount;
    total_ += e.amount;
  }
  for (int i = 0; i < length_; ++i) {
    if (days_[static_cast<size_t>(i)] > biggest_) {
      biggest_ = days_[static_cast<size_t>(i)];
      biggestDay_ = i + 1;
    }
  }
}

int64_t MonthSpend::on(const int dayOfMonth) const {
  if (dayOfMonth < 1 || dayOfMonth > length_) return 0;
  return days_[static_cast<size_t>(dayOfMonth - 1)];
}

int shadeLevel(const int64_t spend, const int64_t biggest) {
  if (spend <= 0 || biggest <= 0) return 0;
  if (spend * 100 < biggest * 34) return 1;
  if (spend * 100 < biggest * 67) return 2;
  return 3;
}

namespace {
// Whole major units of `amount` minor units; 10^decimals for decimals 0-2 (anything else counts as 0).
int64_t wholeUnits(const int64_t amount, const int decimals) {
  return decimals == 2 ? amount / 100 : decimals == 1 ? amount / 10 : amount;
}
}  // namespace

std::string shortAmount(const int64_t minor, const int decimals) {
  if (minor <= 0) return std::string();
  const int64_t amount = wholeUnits(minor, decimals);
  if (amount < 1) return "<1";
  char text[24];
  if (amount < 1000) {
    snprintf(text, sizeof(text), "%lld", static_cast<long long>(amount));
  } else if (amount < 1'000'000) {
    snprintf(text, sizeof(text), "%lldk", static_cast<long long>(amount / 1000));
  } else {
    const long long tenths = static_cast<long long>((amount + 50'000) / 100'000);  // rounded to 0.1 million
    snprintf(text, sizeof(text), "%lld.%lldM", tenths / 10, tenths % 10);
  }
  return text;
}

void compactAmount(const int64_t minor, const std::span<char> out, const int decimals) {
  if (out.empty()) return;
  const int64_t amount = wholeUnits(minor, decimals);
  const auto n = static_cast<long long>(amount);
  if (minor <= 0) {
    out[0] = '\0';
  } else if (amount < 1) {
    snprintf(out.data(), out.size(), "<1");
  } else if (amount < 1000) {
    snprintf(out.data(), out.size(), "%lld", n);
  } else if (amount < 1'000'000) {
    snprintf(out.data(), out.size(), "%lldk", n / 1000);
  } else {
    snprintf(out.data(), out.size(), "%lldM", (n + 500'000) / 1'000'000);
  }
}

int64_t stepDay(const int64_t selected, const int delta, const int64_t today) {
  const int64_t next = selected + delta;
  if (next > today || next < tasks::dayOfCivil(1970, 1, 1)) return selected;
  return next;
}

int64_t dayForMonth(const int year, const int month, const int64_t today) {
  int nowYear = 0, nowMonth = 0, dom = 0;
  tasks::civilOfDay(today, nowYear, nowMonth, dom);
  return (year == nowYear && month == nowMonth) ? today : tasks::dayOfCivil(year, month, 1);
}

bool shiftViewedMonth(int& year, int& month, const int delta, const int64_t today) {
  int nowYear = 0, nowMonth = 0, dom = 0;
  tasks::civilOfDay(today, nowYear, nowMonth, dom);
  const int index = year * 12 + (month - 1) + delta;
  const int newYear = index / 12;
  const int newMonth = index % 12 + 1;
  if (index < 0 || newYear < 1970 || index > nowYear * 12 + (nowMonth - 1)) return false;
  year = newYear;
  month = newMonth;
  return true;
}

}  // namespace expenses
