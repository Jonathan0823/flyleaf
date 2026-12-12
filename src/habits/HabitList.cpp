#include "HabitList.h"

#include <algorithm>
#include <cstring>

#include "LinkedCheck.h"
#include "records/RecordId.h"

namespace habits {

namespace {
// Only the default Habits file feeds the Linked Habit check's "no links" shortcut.
void noteHabitList(bool ok, const HabitVec& habits) {
  const bool any = std::any_of(habits.begin(), habits.end(), [](const Habit& h) { return h.link != Link::None; });
  habitlinker::noteHabitFile(ok, any);
}
}  // namespace

HabitList::HabitList(records::RecordIo& io, const char* path)
    : list(io, path, kSchemaVersion, kMaxHabits, parseHabit,
           std::strcmp(path, kHabitsPath) == 0 ? noteHabitList : nullptr) {}

bool HabitList::load() { return list.load(); }

HabitList::Result HabitList::add(std::string_view title, Link link, uint32_t amount, int64_t now, uint32_t random,
                                 std::string* newId) {
  if (!list.loaded()) return Result::IoError;
  const std::string clean = tasks::cleanTitle(title);
  if (clean.empty()) return Result::BadTitle;
  if (!validLink(link, amount)) return Result::BadLink;
  if (list.store().liveCount() >= kMaxHabits) return Result::CapReached;
  const std::string id = records::makeId(now > 0 ? now * 1000 : 0, random);
  const Result r = fromStore(list.put(newHabitLine(id, now, clean, link, link == Link::None ? 0 : amount)));
  if (r != Result::Ok) return r;
  if (newId) *newId = id;
  return Result::Ok;
}

HabitList::Result HabitList::update(const std::string& id, const HabitEdit& edit, int64_t stamp) {
  if (!list.loaded()) return Result::IoError;
  const auto* e = list.entry(id);
  if (!e || e->header.isDeleted()) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (edit.title && edit.title->empty()) return Result::BadTitle;
  if (edit.setLink && !validLink(edit.link, edit.amount)) return Result::BadLink;
  return replaceLine(withEdit(e->line, edit, stamp));
}

HabitList::Result HabitList::setBest(const std::string& id, uint32_t best, int64_t now) {
  if (!list.loaded()) return Result::IoError;
  const Habit* h = find(id);
  const auto* e = list.entry(id);
  if (!h || !e) return Result::NotFound;
  if (e->header.version > kSchemaVersion) return Result::NewerSchema;
  if (h->best == best) return Result::Ok;
  const int64_t stamp = now > h->updated ? now : h->updated;
  return replaceLine(withBest(e->line, best, stamp));
}

HabitList::Result HabitList::remove(const std::string& id, int64_t now) {
  if (!list.loaded()) return Result::IoError;
  return fromStore(list.remove(id, now));
}

}  // namespace habits
