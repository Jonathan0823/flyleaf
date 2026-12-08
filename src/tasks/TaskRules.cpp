#include "TaskRules.h"

#include <algorithm>
#include <cstdio>
#include <numeric>

#include "records/JsonLine.h"

namespace tasks {

namespace {

int64_t floorDiv(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
  return q;
}

// Howard Hinnant's civil-date algorithms (days since 1970-01-01).
int64_t daysFromCivil(int64_t y, int m, int d) {
  y -= m <= 2;
  const int64_t era = floorDiv(y, 400);
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

void civilFromDays(int64_t z, int64_t& y, int& m, int& d) {
  z += 719468;
  const int64_t era = floorDiv(z, 146097);
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  y = yoe + era * 400;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  y += m <= 2;
}

bool isLeap(int64_t y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int daysInMonth(int64_t y, int m) {
  static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return m == 2 && isLeap(y) ? 29 : kDays[m - 1];
}

bool isOpen(const Task& t) { return !t.done; }

}  // namespace

int64_t dayOf(int64_t utcEpoch, int32_t utcOffsetSeconds) { return floorDiv(utcEpoch + utcOffsetSeconds, 86400); }

void civilOfDay(int64_t day, int& year, int& month, int& dayOfMonth) {
  int64_t y = 0;
  civilFromDays(day, y, month, dayOfMonth);
  year = static_cast<int>(y);
}

int64_t dayOfCivil(int year, int month, int dayOfMonth) { return daysFromCivil(year, month, dayOfMonth); }

int monthLength(int year, int month) { return daysInMonth(year, month); }

int weekdayOfDay(int64_t day) {
  // Day 0 (1970-01-01) was a Thursday, which is 3 with Monday = 0.
  const int64_t w = (day + 3) % 7;
  return static_cast<int>(w < 0 ? w + 7 : w);
}

bool parseDay(std::string_view text, int64_t& day) {
  if (text.size() != 10 || text[4] != '-' || text[7] != '-') return false;
  auto digits = [&](size_t from, size_t count, int& out) {
    out = 0;
    for (size_t i = from; i < from + count; ++i) {
      if (text[i] < '0' || text[i] > '9') return false;
      out = out * 10 + (text[i] - '0');
    }
    return true;
  };
  int y = 0, m = 0, d = 0;
  if (!digits(0, 4, y) || !digits(5, 2, m) || !digits(8, 2, d)) return false;
  if (m < 1 || m > 12 || d < 1 || d > daysInMonth(y, m)) return false;
  day = daysFromCivil(y, m, d);
  return true;
}

bool dayIsStorable(int64_t day) { return day >= dayOfCivil(0, 1, 1) && day <= dayOfCivil(9999, 12, 31); }

std::string formatDay(int64_t day) {
  int64_t y = 0;
  int m = 0, d = 0;
  civilFromDays(day, y, m, d);
  char buf[24];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d", static_cast<int>(y), m, d);
  return buf;
}

DayContext makeDayContext(int64_t utcNow, int32_t utcOffsetSeconds) {
  DayContext c;
  c.utcOffset = utcOffsetSeconds;
  c.now = utcNow;
  c.valid = records::clockIsSane(utcNow);
  if (c.valid) c.today = dayOf(utcNow, utcOffsetSeconds);
  return c;
}

bool dayChanged(const DayContext& drawn, const DayContext& current) {
  if (drawn.valid != current.valid) return true;
  return drawn.valid && drawn.today != current.today;
}

std::string_view trimJsonSpace(std::string_view s) {
  auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
  while (!s.empty() && space(s.front())) s.remove_prefix(1);
  while (!s.empty() && space(s.back())) s.remove_suffix(1);
  return s;
}

bool parseRepeat(std::string_view text, RepeatRule& out) {
  std::vector<records::Member> members;
  if (!records::scanObject(text, members) || members.size() != 1) return false;
  const records::Member& m = members[0];
  RepeatRule r;
  auto number = [](std::string_view v, int64_t& n) {
    if (v.empty() || v.size() > 4) return false;
    n = 0;
    for (char c : v) {
      if (c < '0' || c > '9') return false;
      n = n * 10 + (c - '0');
    }
    return true;
  };
  int64_t n = 0;
  if (records::keyIs(m.key, "every")) {
    if (!number(m.value, n) || n < 1 || n > 365) return false;
    r.kind = RepeatRule::Kind::Every;
    r.every = static_cast<uint16_t>(n);
  } else if (records::keyIs(m.key, "md")) {
    if (!number(m.value, n) || n < 1 || n > 31) return false;
    r.kind = RepeatRule::Kind::MonthDay;
    r.monthDay = static_cast<uint8_t>(n);
  } else if (records::keyIs(m.key, "wd")) {
    std::string_view v = m.value;
    v = trimJsonSpace(v);
    if (v.size() < 3 || v.front() != '[' || v.back() != ']') return false;
    v = v.substr(1, v.size() - 2);
    while (true) {
      const size_t comma = v.find(',');
      const std::string_view item = trimJsonSpace(v.substr(0, comma));
      if (!number(item, n) || n > 6) return false;
      r.weekdays |= static_cast<uint8_t>(1u << n);
      if (comma == std::string_view::npos) break;
      v = v.substr(comma + 1);
    }
    r.kind = RepeatRule::Kind::Weekdays;
  } else {
    return false;
  }
  out = r;
  return true;
}

std::string repeatJson(const RepeatRule& rule) {
  switch (rule.kind) {
    case RepeatRule::Kind::Every:
      return "{\"every\":" + std::to_string(rule.every) + "}";
    case RepeatRule::Kind::MonthDay:
      return "{\"md\":" + std::to_string(rule.monthDay) + "}";
    case RepeatRule::Kind::Weekdays: {
      std::string out = "{\"wd\":[";
      bool first = true;
      for (int d = 0; d < 7; ++d) {
        if (!(rule.weekdays & (1u << d))) continue;
        if (!first) out += ',';
        out += std::to_string(d);
        first = false;
      }
      return out + "]}";
    }
    case RepeatRule::Kind::None:
      break;
  }
  return "{}";
}

RepeatMenu repeatMenu(const RepeatRule& current, int64_t anchor) {
  RepeatMenu menu;
  int year = 0, month = 0, dom = 1;
  civilOfDay(anchor, year, month, dom);
  menu.weeklyDay = weekdayOfDay(anchor);
  menu.monthDay = dom;
  switch (current.kind) {
    case RepeatRule::Kind::None:
      break;
    case RepeatRule::Kind::Every:
      menu.current = current.every == 1 ? RepeatPreset::Daily : RepeatPreset::EveryN;
      break;
    case RepeatRule::Kind::Weekdays: {
      const uint8_t mask = current.weekdays & 0x7f;
      if (mask != 0 && (mask & (mask - 1)) == 0) {  // exactly one day
        menu.current = RepeatPreset::Weekly;
        for (int d = 0; d < 7; ++d) {
          if (mask & (1u << d)) menu.weeklyDay = d;
        }
      } else {
        menu.current = mask == 0x1f ? RepeatPreset::Workdays : RepeatPreset::ChooseDays;
      }
      break;
    }
    case RepeatRule::Kind::MonthDay:
      menu.current = RepeatPreset::Monthly;
      menu.monthDay = current.monthDay;
      break;
  }
  return menu;
}

RepeatRule presetRule(RepeatPreset preset, const RepeatMenu& menu, uint16_t value) {
  RepeatRule r;
  switch (preset) {
    case RepeatPreset::None:
      break;
    case RepeatPreset::Daily:
      value = 1;
      [[fallthrough]];
    case RepeatPreset::EveryN:
      if (value < 1 || value > 365) break;
      r.kind = RepeatRule::Kind::Every;
      r.every = value;
      break;
    case RepeatPreset::Weekly:
      value = static_cast<uint16_t>(1u << menu.weeklyDay);
      [[fallthrough]];
    case RepeatPreset::ChooseDays:
      if ((value & 0x7f) == 0 || value > 0x7f) break;
      r.kind = RepeatRule::Kind::Weekdays;
      r.weekdays = static_cast<uint8_t>(value);
      break;
    case RepeatPreset::Workdays:
      r.kind = RepeatRule::Kind::Weekdays;
      r.weekdays = 0x1f;
      break;
    case RepeatPreset::Monthly:
      if (menu.monthDay < 1 || menu.monthDay > 31) break;
      r.kind = RepeatRule::Kind::MonthDay;
      r.monthDay = static_cast<uint8_t>(menu.monthDay);
      break;
  }
  return r;
}

bool sameRule(const RepeatRule& a, const RepeatRule& b) {
  if (a.kind != b.kind) return false;
  switch (a.kind) {
    case RepeatRule::Kind::Every:
      return a.every == b.every;
    case RepeatRule::Kind::Weekdays:
      return a.weekdays == b.weekdays;
    case RepeatRule::Kind::MonthDay:
      return a.monthDay == b.monthDay;
    case RepeatRule::Kind::None:
      break;
  }
  return true;
}

int64_t firstOnOrAfter(const RepeatRule& rule, int64_t day) {
  switch (rule.kind) {
    case RepeatRule::Kind::Weekdays: {
      if (rule.weekdays == 0) return day;
      int64_t d = day;
      while (!(rule.weekdays & (1u << weekdayOfDay(d)))) ++d;
      return d;
    }
    case RepeatRule::Kind::MonthDay: {
      int y = 0, m = 0, dom = 0;
      civilOfDay(day, y, m, dom);
      for (int i = 0; i < 2; ++i) {
        const int64_t target = dayOfCivil(y, m, std::min<int>(rule.monthDay, monthLength(y, m)));
        if (target >= day) return target;
        if (++m > 12) {
          m = 1;
          ++y;
        }
      }
      return day;  // unreachable: the next month's date is always later
    }
    case RepeatRule::Kind::Every:
    case RepeatRule::Kind::None:
      break;
  }
  return day;
}

int64_t nextDue(const RepeatRule& rule, int64_t currentDue, int64_t today) {
  const int64_t base = std::max(currentDue, today);
  if (rule.kind == RepeatRule::Kind::Every && rule.every > 0) {
    return currentDue + ((base - currentDue) / rule.every + 1) * rule.every;
  }
  return firstOnOrAfter(rule, base + 1);
}

bool parseTask(std::string_view line, Task& out, bool* outOfMemory) {
  if (outOfMemory) *outOfMemory = false;
  records::Header h;
  if (!records::parseHeader(line, h) || h.type != kType || h.isDeleted()) return false;
  Task t;
  t.created = h.created;
  t.updated = h.updated;
  t.version = h.version;
  std::string title;
  if (!records::fieldString(line, "title", title)) return false;
  std::string due;
  if (records::fieldString(line, "due", due)) {
    int64_t day = 0;
    if (parseDay(due, day)) {
      t.hasDue = true;
      t.due = day;
    }
  }
  records::fieldBool(line, "done", t.done);
  records::fieldInt(line, "dt", t.doneAt);
  records::fieldBool(line, "pin", t.pinned);
  if (records::fieldInt(line, "pt", t.undoTick) && t.undoTick > 0) {
    std::string undoDue;
    if (records::fieldString(line, "pd", undoDue)) t.undoHasDue = parseDay(undoDue, t.undoDue);
    records::fieldBool(line, "pp", t.undoPinned);
  }
  std::string_view rep;
  if (h.version >= 2 && records::fieldRaw(line, "rep", rep)) {
    RepeatRule rule;
    if (parseRepeat(rep, rule)) t.rep = rule;  // malformed: an ordinary Task, line left alone
  }
  if (!records::assignChecked(t.id, h.id) || !records::assignChecked(t.title, title)) {
    if (outOfMemory) *outOfMemory = true;
    return false;
  }
  out = std::move(t);
  return true;
}

std::string cleanTitle(std::string_view title) {
  size_t b = 0, e = title.size();
  auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
  while (b < e && space(title[b])) ++b;
  while (e > b && space(title[e - 1])) --e;
  return records::truncateUtf8(title.substr(b, e - b), kMaxTitleBytes);
}

std::string newTaskLine(std::string_view id, int64_t now, std::string_view cleanedTitle, bool hasDue, int64_t due,
                        bool pinned, const RepeatRule& rep) {
  records::Header h;
  h.id = std::string(id);
  h.type = kType;
  h.version = rep.active() ? 2 : 1;  // only a line carrying a rule is v2
  h.created = now;
  h.updated = now;
  records::LineWriter w = records::newRecordWriter(h);
  w.str("title", cleanedTitle);
  if (hasDue) w.str("due", formatDay(due));
  if (pinned) w.boolean("pin", true);
  if (rep.active()) w.raw("rep", repeatJson(rep));
  return w.finish();
}

std::string withDone(std::string_view line, bool done, int64_t now, int64_t updatedFloor) {
  const std::string stamp = std::to_string(now);
  const std::string updated = std::to_string(std::max(now, updatedFloor));
  return records::setFields(line, {{"u", updated}, {"done", done ? "true" : "false"}, {"dt", done ? stamp : "0"}});
}

std::string withPinned(std::string_view line, bool pinned, int64_t now) {
  return records::setFields(line, {{"u", std::to_string(now)}, {"pin", pinned ? "true" : "false"}});
}

std::string withDue(std::string_view line, bool hasDue, int64_t due, int64_t now) {
  // No way to drop a member, so "no due date" is an empty string (parseTask reads it as none).
  const std::string value = hasDue ? "\"" + formatDay(due) + "\"" : "\"\"";
  std::string_view raw;
  if (records::fieldRaw(line, "pt", raw)) {  // a tick saved before this date change can no longer be undone
    return records::setFields(line, {{"u", std::to_string(now)}, {"due", value}, {"pt", "0"}});
  }
  return records::setFields(line, {{"u", std::to_string(now)}, {"due", value}});
}

std::string withEdit(std::string_view line, const TaskEdit& edit, int64_t stamp, int64_t updatedFloor) {
  const std::string text = std::to_string(stamp);
  std::vector<std::pair<std::string, std::string>> fields{{"u", std::to_string(std::max(stamp, updatedFloor))}};
  if (edit.title) fields.emplace_back("title", records::quoteString(*edit.title));
  if (edit.setDue) fields.emplace_back("due", edit.hasDue ? "\"" + formatDay(edit.due) + "\"" : "\"\"");
  if (edit.pinned) fields.emplace_back("pin", *edit.pinned ? "true" : "false");
  if (edit.done) {
    fields.emplace_back("done", *edit.done ? "true" : "false");
    fields.emplace_back("dt", *edit.done ? text : "0");
  }
  std::string_view raw;
  if (edit.stampTickTime) {
    fields.emplace_back("dt", text);
    fields.emplace_back("pt", text);
    fields.emplace_back("pd", edit.undoHasDue ? "\"" + formatDay(edit.undoDue) + "\"" : "\"\"");
    fields.emplace_back("pp", edit.undoPinned ? "true" : "false");
  } else if ((edit.setDue || edit.rep) && records::fieldRaw(line, "pt", raw)) {
    fields.emplace_back("pt", "0");  // the saved state no longer matches: the tick can't be undone
  }
  if (edit.rep) {
    std::string_view existing;
    if (edit.rep->active()) {
      fields.emplace_back("rep", repeatJson(*edit.rep));
      fields.emplace_back("v", "2");
    } else if (records::fieldRaw(line, "rep", existing)) {
      fields.emplace_back("rep", "null");
      fields.emplace_back("v", "1");
    }
  }
  return records::setFields(line, fields);
}

std::string withUntick(std::string_view line, const Task& t, int64_t stamp) {
  return records::setFields(line, {{"u", std::to_string(stamp)},
                                   {"due", t.undoHasDue ? "\"" + formatDay(t.undoDue) + "\"" : "\"\""},
                                   {"pin", t.undoPinned ? "true" : "false"},
                                   {"dt", "0"},
                                   {"pt", "0"}});
}

bool tickedToday(const Task& t, const DayContext& ctx) {
  return ctx.valid && t.rep.active() && !t.done && t.doneAt > 0 && t.undoTick == t.doneAt &&
         dayOf(t.doneAt, ctx.utcOffset) == ctx.today;
}

std::vector<TodayRow> todayRows(std::span<const Task> tasks, const DayContext& ctx) {
  std::vector<TodayRow> rows;
  for (size_t i = 0; i < tasks.size(); ++i) {
    const Task& t = tasks[i];
    if (!isOpen(t) || tickedToday(t, ctx)) continue;
    if (ctx.valid && t.hasDue && t.due < ctx.today) {
      rows.push_back({i, Group::Overdue});
    } else if (ctx.valid && t.hasDue && t.due == ctx.today) {
      rows.push_back({i, Group::DueToday});
    } else if (t.pinned) {
      rows.push_back({i, Group::Pinned});
    }
  }
  std::stable_sort(rows.begin(), rows.end(), [&](const TodayRow& a, const TodayRow& b) {
    if (a.group != b.group) return a.group < b.group;
    const Task& x = tasks[a.index];
    const Task& y = tasks[b.index];
    if (a.group == Group::Overdue && x.due != y.due) return x.due < y.due;
    if (x.created != y.created) return x.created < y.created;
    return x.id < y.id;
  });
  return rows;
}

std::vector<size_t> allOpenRows(std::span<const Task> tasks, const DayContext& ctx) {
  std::vector<size_t> rows(tasks.size());
  std::iota(rows.begin(), rows.end(), size_t{0});
  rows.erase(std::remove_if(rows.begin(), rows.end(),
                            [&](size_t i) { return !isOpen(tasks[i]) || tickedToday(tasks[i], ctx); }),
             rows.end());
  std::stable_sort(rows.begin(), rows.end(), [&](size_t a, size_t b) {
    const Task& x = tasks[a];
    const Task& y = tasks[b];
    if (x.hasDue != y.hasDue) return x.hasDue;
    if (x.hasDue && x.due != y.due) return x.due < y.due;
    if (x.created != y.created) return x.created < y.created;
    return x.id < y.id;
  });
  return rows;
}

std::vector<size_t> recentDoneRows(std::span<const Task> tasks, const DayContext& ctx, int withinDays) {
  std::vector<size_t> rows;
  if (!ctx.valid) return rows;
  const int64_t oldest = ctx.today - std::max(withinDays, 0);
  for (size_t i = 0; i < tasks.size(); ++i) {
    const Task& t = tasks[i];
    if (tickedToday(t, ctx)) {
      rows.push_back(i);
      continue;
    }
    if (!t.done || t.doneAt <= 0) continue;
    const int64_t doneDay = dayOf(t.doneAt, ctx.utcOffset);
    if (doneDay >= oldest && doneDay <= ctx.today) rows.push_back(i);  // not from a future Day (clock set back)
  }
  std::stable_sort(rows.begin(), rows.end(), [&](size_t a, size_t b) {
    if (tasks[a].doneAt != tasks[b].doneAt) return tasks[a].doneAt > tasks[b].doneAt;
    return tasks[a].id < tasks[b].id;
  });
  // The cap is for done history only: a recurring Task ticked today shows nowhere else, so it always stays
  // reachable for its untick.
  size_t doneKept = 0;
  std::erase_if(rows, [&](size_t i) { return !tickedToday(tasks[i], ctx) && ++doneKept > kMaxDoneShown; });
  return rows;
}

size_t openCount(std::span<const Task> tasks) {
  return static_cast<size_t>(std::count_if(tasks.begin(), tasks.end(), isOpen));
}

}  // namespace tasks
