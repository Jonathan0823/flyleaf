#include "TickLog.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include "records/JsonLine.h"
#include "records/Record.h"
#include "records/RecordId.h"

namespace habits {

namespace {

bool parseTick(std::string_view line, Tick& out) {
  records::Header h;
  if (!records::parseHeader(line, h) || h.type != kTickType || h.id.size() != records::kIdLength) return false;
  std::string habit;
  std::string dayText;
  if (!records::fieldString(line, "habit", habit) || habit.size() != records::kIdLength || !records::isValidId(habit)) {
    return false;
  }
  if (!records::fieldString(line, "day", dayText)) return false;
  Tick t;
  if (!tasks::parseDay(dayText, t.day)) return false;
  memcpy(t.id, h.id.data(), records::kIdLength);
  memcpy(t.habit, habit.data(), records::kIdLength);
  t.created = h.created;
  t.deleted = h.isDeleted();
  t.version = h.version;
  records::fieldBool(line, "auto", t.automatic);
  out = t;
  return true;
}

}  // namespace

const Tick* MonthTicks::find(std::string_view habit, int64_t day) const {
  const Tick* other = nullptr;
  for (const Tick& t : list) {
    if (t.day != day || std::string_view(t.habit) != habit) continue;
    if (!t.deleted) return &t;
    other = &t;
  }
  return other;
}

bool MonthTicks::ticked(std::string_view habit, int64_t day) const {
  const Tick* t = find(habit, day);
  return t != nullptr && !t->deleted;
}

TickState MonthTicks::state(std::string_view habit, int64_t day) const {
  const Tick* t = find(habit, day);
  if (t == nullptr) return TickState::None;
  if (!t->deleted) return TickState::Live;
  return t->automatic ? TickState::UndoneAuto : TickState::None;
}

int64_t MonthTicks::newestDay() const {
  int64_t newest = kNoDay;
  for (const Tick& t : list) {
    if (newest == kNoDay || t.day > newest) newest = t.day;
  }
  return newest;
}

TickLog::TickLog(records::RecordIo& io, const char* dir) : log(io, dir, kTickSchemaVersion) {}

TickLog::Result TickLog::map(records::MonthlyLog::Result r) {
  using R = records::MonthlyLog::Result;
  switch (r) {
    case R::Ok:
      return Result::Ok;
    case R::NewerSchema:
      return Result::NewerSchema;
    case R::TooLarge:
      return Result::TooLarge;
    case R::OutOfMemory:
      return Result::OutOfMemory;
    case R::BadRecord:
    case R::IoError:
      break;
  }
  return Result::IoError;
}

bool TickLog::load(int year, int month, MonthTicks& out) const {
  out.year = year;
  out.month = month;
  out.list.clear();
  records::LineList all;
  if (!log.readMonth(year, month, all)) return false;
  const records::LineList latest = records::MonthlyLog::latestPerId(all, /*includeDeleted=*/true);
  if (!records::psram::canAllocate(latest.size() * sizeof(Tick) + 1)) return false;
  out.list.reserve(latest.size());
  for (const auto& line : latest) {
    Tick t;
    if (!parseTick(std::string_view(line.data(), line.size()), t)) continue;
    int y = 0, m = 0, d = 0;
    tasks::civilOfDay(t.day, y, m, d);
    if (y != year || m != month) continue;  // not this month's Tick: leave it out
    out.list.push_back(t);
  }
  return true;
}

TickLog::Result TickLog::set(MonthTicks& view, std::string_view habit, int64_t day, bool on, bool automatic,
                             int64_t now, uint32_t random) {
  if (!records::clockIsSane(now)) return Result::NoClock;
  int y = 0, m = 0, d = 0;
  tasks::civilOfDay(day, y, m, d);
  if (y != view.year || m != view.month || habit.size() != records::kIdLength) return Result::BadDay;

  // Which existing Ticks change: ticking revives or creates one, un-ticking deletes every live one.
  std::vector<size_t> targets;
  const Tick* existing = nullptr;
  for (size_t i = 0; i < view.list.size(); ++i) {
    const Tick& t = view.list[i];
    if (t.day != day || std::string_view(t.habit) != habit) continue;
    if (!on && !t.deleted) targets.push_back(i);
    if (on && !t.deleted) return Result::Ok;  // already ticked: never a second Tick
    if (on && existing == nullptr) existing = &t;
  }
  if (!on && targets.empty()) return Result::Ok;
  // Rewriting would drop the fields a newer firmware added, and the newer line would lose to ours.
  if (existing != nullptr && existing->version > kTickSchemaVersion) return Result::NewerSchema;
  if (std::any_of(targets.begin(), targets.end(),
                  [&](size_t index) { return view.list[index].version > kTickSchemaVersion; })) {
    return Result::NewerSchema;
  }

  auto lineFor = [&](const char* id, int64_t created, bool deleted) {
    records::Header h;
    h.id = id;
    h.type = kTickType;
    h.version = kTickSchemaVersion;
    h.created = created;
    h.updated = now;
    h.deleted = deleted ? now : 0;
    records::LineWriter w = records::newRecordWriter(h);
    w.str("habit", habit).str("day", tasks::formatDay(day)).boolean("auto", automatic);
    return w.finish();
  };

  if (on) {
    Tick fresh;
    if (existing != nullptr) {
      fresh = *existing;
    } else {
      const std::string id = records::makeId(now * 1000, random);
      memcpy(fresh.id, id.data(), records::kIdLength);
      memcpy(fresh.habit, habit.data(), records::kIdLength);
      fresh.day = day;
      fresh.created = now;
    }
    fresh.deleted = false;
    fresh.automatic = automatic;
    if (existing == nullptr && !records::reserveOneMore(view.list)) return Result::OutOfMemory;
    const Result r = map(log.append(y, m, lineFor(fresh.id, fresh.created, false)));
    if (r != Result::Ok) return r;
    if (existing != nullptr) {
      for (Tick& t : view.list) {
        if (std::string_view(t.id) == std::string_view(fresh.id)) t = fresh;
      }
    } else {
      view.list.push_back(fresh);
    }
    return Result::Ok;
  }

  for (size_t index : targets) {
    Tick t = view.list[index];
    // Keep "auto" as it was when the owner takes back a Tick: an undone automatic Tick holds.
    const bool wasAuto = t.automatic;
    const std::string line = [&] {
      records::Header h;
      h.id = t.id;
      h.type = kTickType;
      h.version = kTickSchemaVersion;
      h.created = t.created;
      h.updated = now;
      h.deleted = now;
      records::LineWriter w = records::newRecordWriter(h);
      w.str("habit", habit).str("day", tasks::formatDay(day)).boolean("auto", wasAuto);
      return w.finish();
    }();
    const Result r = map(log.append(y, m, line));
    if (r != Result::Ok) return r;
    view.list[index].deleted = true;
  }
  return Result::Ok;
}

MonthTicks* TickBook::view(int year, int month) {
  ++clock;
  for (int i = 0; i < 2; ++i) {
    if (filled[i] && slots[i].year == year && slots[i].month == month) {
      stamp[i] = clock;
      return &slots[i];
    }
  }
  // Replace the empty slot, else the least recently used one.
  int victim = !filled[0] ? 0 : !filled[1] ? 1 : (stamp[0] <= stamp[1] ? 0 : 1);
  filled[victim] = false;
  if (!ticks.load(year, month, slots[victim])) {
    failed = true;
    return nullptr;
  }
  filled[victim] = true;
  stamp[victim] = clock;
  return &slots[victim];
}

bool TickBook::ticked(std::string_view habit, int64_t day) {
  int y = 0, m = 0, d = 0;
  tasks::civilOfDay(day, y, m, d);
  const MonthTicks* v = view(y, m);
  return v != nullptr && v->ticked(habit, day);
}

TickState TickBook::state(std::string_view habit, int64_t day) {
  int y = 0, m = 0, d = 0;
  tasks::civilOfDay(day, y, m, d);
  const MonthTicks* v = view(y, m);
  return v != nullptr ? v->state(habit, day) : TickState::None;
}

const MonthTicks* TickBook::peek(int year, int month, MonthTicks& scratch) {
  for (int i = 0; i < 2; ++i) {
    if (filled[i] && slots[i].year == year && slots[i].month == month) return &slots[i];
  }
  if (!ticks.load(year, month, scratch)) {
    failed = true;
    return nullptr;
  }
  return &scratch;
}

int64_t TickBook::newestDay(int64_t today) {
  if (newestKnown && newestToday == today) return newest;
  int y = 0, m = 0, d = 0;
  tasks::civilOfDay(today, y, m, d);
  int64_t found = kNoDay;
  MonthTicks scratch;
  for (int step = 0; step < 2; ++step) {
    int ny = y, nm = m + step;
    if (nm > 12) {
      nm = 1;
      ny++;
    }
    // Today's month is wanted next (Ticks, streaks): keep it when a slot is free, so it is read once.
    const bool keep = step == 0 && (!filled[0] || !filled[1]);
    const MonthTicks* v = keep ? view(ny, nm) : peek(ny, nm, scratch);
    if (v == nullptr) return kNewestUnknown;
    const int64_t day = v->newestDay();
    if (day != kNoDay && (found == kNoDay || day > found)) found = day;
  }
  newestKnown = true;
  newestToday = today;
  newest = found;
  return found;
}

bool TickBook::inNewestWindow(int64_t day) const {
  int ty = 0, tm = 0, dy = 0, dm = 0, d = 0;
  tasks::civilOfDay(newestToday, ty, tm, d);
  tasks::civilOfDay(day, dy, dm, d);
  const int ahead = (dy * 12 + dm) - (ty * 12 + tm);
  return ahead == 0 || ahead == 1;
}

TickLog::Result TickBook::set(std::string_view habit, int64_t day, bool on, bool automatic, int64_t now,
                              uint32_t random) {
  int y = 0, m = 0, d = 0;
  tasks::civilOfDay(day, y, m, d);
  MonthTicks* v = view(y, m);
  if (v == nullptr) return TickLog::Result::IoError;
  const TickLog::Result r = ticks.set(*v, habit, day, on, automatic, now, random);
  // A new Tick Day on file: remember it instead of reading the months again.
  if (r == TickLog::Result::Ok && on && newestKnown && inNewestWindow(day) && (newest == kNoDay || day > newest)) {
    newest = day;
  }
  return r;
}

void TickBook::swap(TickBook& other) {
  std::swap(slots[0], other.slots[0]);
  std::swap(slots[1], other.slots[1]);
  std::swap(filled[0], other.filled[0]);
  std::swap(filled[1], other.filled[1]);
  std::swap(stamp[0], other.stamp[0]);
  std::swap(stamp[1], other.stamp[1]);
  std::swap(clock, other.clock);
  std::swap(failed, other.failed);
  std::swap(newestKnown, other.newestKnown);
  std::swap(newestToday, other.newestToday);
  std::swap(newest, other.newest);
}

void TickBook::clear() {
  filled[0] = filled[1] = false;
  failed = false;
  newestKnown = false;
  slots[0] = MonthTicks();
  slots[1] = MonthTicks();
}

}  // namespace habits
