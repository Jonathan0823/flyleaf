#include "HabitRules.h"

#include <iterator>

#include "records/JsonLine.h"

namespace habits {

namespace {
const char* linkName(Link link) {
  switch (link) {
    case Link::Reading:
      return "read";
    case Link::Focus:
      return "focus";
    case Link::Expense:
      return "expense";
    case Link::None:
      break;
  }
  return "";
}

uint32_t maxAmount(Link link) {
  switch (link) {
    case Link::Reading:
      return kMaxReadMinutes;
    case Link::Expense:
      return kExpenseLinkAmount;
    case Link::Focus:
    case Link::None:
      break;
  }
  return kMaxFocusSessions;
}

std::vector<std::pair<std::string, std::string>> linkFields(Link link, uint32_t amount) {
  if (link == Link::None) return {{"link", "\"\""}, {"n", "0"}};
  return {{"link", records::quoteString(linkName(link))}, {"n", std::to_string(amount)}};
}
}  // namespace

bool validLink(Link link, uint32_t amount) {
  if (link == Link::None) return true;
  return amount >= 1 && amount <= maxAmount(link);
}

bool parseHabit(std::string_view line, Habit& out, bool* outOfMemory) {
  if (outOfMemory) *outOfMemory = false;
  records::Header h;
  if (!records::parseHeader(line, h) || h.type != kType || h.isDeleted()) return false;
  std::string title;
  if (!records::fieldString(line, "title", title)) return false;
  Habit habit;
  habit.created = h.created;
  habit.updated = h.updated;
  habit.version = h.version;
  std::string link;
  int64_t n = 0;
  records::fieldString(line, "link", link);
  records::fieldInt(line, "n", n);
  const Link kind = link == "read"      ? Link::Reading
                    : link == "focus"   ? Link::Focus
                    : link == "expense" ? Link::Expense
                                        : Link::None;
  if (kind != Link::None && n >= 1 && n <= static_cast<int64_t>(maxAmount(kind))) {
    habit.link = kind;
    habit.amount = static_cast<uint32_t>(n);
  }
  int64_t best = 0;
  if (records::fieldInt(line, "best", best) && best > 0 && best < 100000) habit.best = static_cast<uint32_t>(best);
  if (!records::assignChecked(habit.id, h.id) || !records::assignChecked(habit.title, title)) {
    if (outOfMemory) *outOfMemory = true;
    return false;
  }
  out = std::move(habit);
  return true;
}

std::string newHabitLine(std::string_view id, int64_t now, std::string_view cleanedTitle, Link link, uint32_t amount) {
  records::Header h;
  h.id = std::string(id);
  h.type = kType;
  h.version = kSchemaVersion;
  h.created = now;
  h.updated = now;
  records::LineWriter w = records::newRecordWriter(h);
  w.str("title", cleanedTitle);
  if (link != Link::None) w.str("link", linkName(link)).num("n", amount);
  return w.finish();
}

std::string withEdit(std::string_view line, const HabitEdit& edit, int64_t stamp) {
  std::vector<std::pair<std::string, std::string>> fields{{"u", std::to_string(stamp)}};
  if (edit.title) fields.emplace_back("title", records::quoteString(*edit.title));
  if (edit.setLink) {
    auto extra = linkFields(edit.link, edit.amount);
    fields.insert(fields.end(), std::make_move_iterator(extra.begin()), std::make_move_iterator(extra.end()));
  }
  return records::setFields(line, fields);
}

std::string withBest(std::string_view line, uint32_t best, int64_t stamp) {
  return records::setFields(line, {{"u", std::to_string(stamp)}, {"best", std::to_string(best)}});
}

int64_t startDay(const Habit& habit, int32_t utcOffset, int64_t today) {
  if (!records::clockIsSane(habit.created)) return today;
  return tasks::dayOf(habit.created, utcOffset);
}

EditCheck canEditDay(const tasks::DayContext& ctx, int64_t day, int64_t start, int64_t newestTickDay) {
  if (!ctx.valid) return EditCheck::ClockUnset;
  if (newestTickDay != kNoDay && ctx.today < newestTickDay) return EditCheck::ClockBehind;
  if (day > ctx.today) return EditCheck::Future;
  if (day < start) return EditCheck::BeforeStart;
  return EditCheck::Ok;
}

int64_t sessionDay(int64_t sessionStart, int32_t utcOffset) { return tasks::dayOf(sessionStart, utcOffset); }

bool linkedMet(const Habit& habit, uint32_t readMinutes, uint32_t focusCompleted, uint32_t expenseCount) {
  switch (habit.link) {
    case Link::Reading:
      return readMinutes >= habit.amount;
    case Link::Focus:
      return focusCompleted >= habit.amount;
    case Link::Expense:
      return expenseCount >= habit.amount;
    case Link::None:
      break;
  }
  return false;
}

bool shouldAutoTick(const Habit& habit, uint32_t readMinutes, uint32_t focusCompleted, TickState state,
                    uint32_t expenseCount) {
  if (state != TickState::None) return false;
  return linkedMet(habit, readMinutes, focusCompleted, expenseCount);
}

}  // namespace habits
