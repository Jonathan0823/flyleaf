#include "HabitApi.h"

#include <algorithm>

#include "HabitWeek.h"

namespace habits::api {

using records::api::error;
using records::api::Get;

namespace {

using R = HabitList::Result;

std::string currentMember(const Habit& h) { return "\"habit\":" + habitJson(h); }

Response failure(R r) {
  switch (r) {
    case R::BadTitle:
      return error(400, "bad_title", "Title is empty");
    case R::BadLink:
      return error(400, "bad_link", "A link needs 1-600 minutes (read), 1-20 sessions (focus) or 1 (expense)");
    case R::CapReached:
      return error(409, "cap_reached", "Too many Habits (20)");
    case R::NotFound:
      return error(404, "not_found", "No such Habit");
    case R::NewerSchema:
      return error(403, "newer_schema", "Written by newer firmware: read-only");
    case R::TooLarge:
      return error(413, "too_large", "Habit is too large");
    case R::OutOfMemory:
      return error(503, "out_of_memory", "Out of memory; try again");
    case R::Ok:
    case R::IoError:
      break;
  }
  return error(500, "io_error", "Could not read or write the Habits file");
}

bool notReady(const HabitList& list, Response& out) {
  if (list.loaded()) return false;
  out = error(500, "io_error", "Could not read the Habits file");
  return true;
}

bool readClientUpdated(std::string_view body, int64_t& u, Response& out) {
  u = 0;
  const Get g = records::api::getInt(body, "u", u);
  if (g == Get::Missing) return true;
  if (g != Get::Ok || !records::api::clientUpdatedValid(u)) {
    out = error(400, "bad_u", "u must be an updated time in UTC epoch seconds");
    return false;
  }
  return true;
}

bool readTitle(std::string_view body, bool required, std::optional<std::string>& title, Response& out) {
  std::string text;
  const Get g = records::api::getString(body, "title", text);
  if (g == Get::Missing) {
    if (!required) return true;
    out = error(400, "bad_title", "title is required");
    return false;
  }
  if (g != Get::Ok) {
    out = error(400, "bad_title", "title must be a string");
    return false;
  }
  if (text.find('\0') != std::string::npos) {  // the row labels are C strings and would cut the title
    out = error(400, "bad_title", "title must not contain NUL");
    return false;
  }
  std::string clean = tasks::cleanTitle(text);
  if (clean.empty()) {
    out = error(400, "bad_title", "Title is empty");
    return false;
  }
  title = std::move(clean);
  return true;
}

// What the body says about the link. `present`: "link" or "amount" was sent. `link`/`amount` are the
// requested values (null link = None). `amountSent`: "amount" given. False = bad input (response filled).
struct LinkRequest {
  bool linkSent = false;
  bool amountSent = false;
  Link link = Link::None;
  int64_t amount = 0;
};

bool readLink(std::string_view body, LinkRequest& req, Response& out) {
  std::string text;
  const Get g = records::api::getString(body, "link", text);
  req.linkSent = g != Get::Missing;
  if (g == Get::WrongType ||
      (g == Get::Ok && text != "read" && text != "focus" && text != "expense" && !text.empty())) {
    out = error(400, "bad_link", "link must be \"read\", \"focus\", \"expense\" or null");
    return false;
  }
  if (g == Get::Ok) {
    req.link = text == "read"      ? Link::Reading
               : text == "focus"   ? Link::Focus
               : text == "expense" ? Link::Expense
                                   : Link::None;
  }
  const Get a = records::api::getInt(body, "amount", req.amount);
  req.amountSent = a != Get::Missing;
  if (a == Get::WrongType || (a == Get::Ok && (req.amount < 0 || req.amount > 100000))) {
    out = error(400, "bad_link", "amount must be a whole number");
    return false;
  }
  return true;
}

}  // namespace

namespace {
std::string habitJsonWithBest(const Habit& h, uint32_t best) {
  records::LineWriter w;
  w.str("id", std::string_view(h.id)).str("title", std::string_view(h.title));
  if (h.link == Link::None) {
    w.raw("link", "null").raw("amount", "null");
  } else {
    w.str("link", h.link == Link::Reading ? "read"
                  : h.link == Link::Focus ? "focus"
                                          : "expense")
        .num("amount", h.amount);
  }
  w.num("best", best)
      .num("created", h.created)
      .num("updated", h.updated)
      .num("version", h.version)
      .boolean("readOnly", h.version > kSchemaVersion);
  return w.finish();
}
}  // namespace

std::string habitJson(const Habit& h) { return habitJsonWithBest(h, h.best); }

std::string habitHistoryJson(const Habit& h, TickBook& book, const tasks::DayContext& ctx) {
  // The same strip and streak the Today screen shows (HabitWeek); all false / 0 while the clock is unset.
  WeekStrip strip;
  book.resetFailure();
  if (ctx.valid) {
    const std::string id(h.id.data(), h.id.size());
    strip = weekStrip([&](int64_t d) { return book.ticked(id, d); }, ctx.today);
  }
  if (book.readFailed()) {
    // A Tick month could not be read (a missing file is just empty): the history is unknown, not unticked.
    std::string json = habitJson(h);
    json.pop_back();
    json += ",\"week\":null,\"streak\":null}";
    return json;
  }
  const uint32_t streak = strip.streak;
  std::string week = "[";
  for (int i = 0; i < kWeekDays; ++i) {
    if (i > 0) week += ",";
    week += strip.ticked[i] ? "true" : "false";
  }
  week += "]";
  // Best as the Habit calendar shows it: the stored best, or the current streak when that is longer.
  std::string json = habitJsonWithBest(h, std::max<uint32_t>(h.best, streak));
  json.pop_back();
  json += ",\"week\":" + week + ",\"streak\":" + std::to_string(streak) + "}";
  return json;
}

namespace {
// One Day total as JSON: the number, or null when there is no source or it could not be read.
std::string totalJson(const std::function<bool(int64_t, uint32_t&)>& source, const int64_t day) {
  uint32_t n = 0;
  return source && source(day, n) ? std::to_string(n) : std::string("null");
}
}  // namespace

void listJson(const HabitList& list, TickBook& book, const tasks::DayContext& ctx,
              const std::function<void(std::string_view)>& sink, const DayTotals& totals) {
  if (ctx.valid) {
    sink("{\"day\":\"" + tasks::formatDay(ctx.today) +
         "\",\"today\":{\"read\":" + totalJson(totals.readMinutes, ctx.today) +
         ",\"focus\":" + totalJson(totals.focusCompleted, ctx.today) + "},\"habits\":[");
  } else {
    sink("{\"day\":null,\"today\":null,\"habits\":[");
  }
  bool first = true;
  for (const Habit& h : list.habits()) {
    if (!first) sink(",");
    first = false;
    sink(habitHistoryJson(h, book, ctx));
  }
  sink("]}");
}

Response tick(HabitList& list, TickBook& book, std::string_view idView, std::string_view body,
              const tasks::DayContext& ctx, uint32_t random) {
  Response out;
  if (!records::api::checkBody(body, out) || notReady(list, out)) return out;
  bool on = false;
  if (records::api::getBool(body, "on", on) != Get::Ok) return error(400, "bad_on", "on must be true or false");
  std::string dayText;
  const Get dg = records::api::getString(body, "day", dayText);
  int64_t day = 0;
  if (dg == Get::WrongType || (dg == Get::Ok && !tasks::parseDay(dayText, day))) {
    return error(400, "bad_day", "day must be a valid YYYY-MM-DD date");
  }
  if (!ctx.valid) return records::api::noClockError();
  if (dg == Get::Ok && day != ctx.today) return error(400, "bad_day", "Only today can be ticked here");
  const std::string id(idView);
  const Habit* h = list.find(id);
  if (!h) return error(404, "not_found", "No such Habit");
  if (h->version > kSchemaVersion) return failure(R::NewerSchema);
  const TickResult r =
      setTick(list, book, id, ctx.today, on, /*automatic=*/false, ctx, book.newestDay(ctx.today), random);
  switch (r) {
    case TickResult::Ok:
      break;
    case TickResult::NotFound:
      return error(404, "not_found", "No such Habit");
    case TickResult::ClockUnset:
      return records::api::noClockError();
    case TickResult::ClockBehind:
      return error(409, "clock_behind", "The device clock is behind its newest Tick: set the date on the device");
    case TickResult::Future:
    case TickResult::BeforeStart:
      return error(400, "bad_day", "Today cannot be ticked for this Habit");
    case TickResult::OutOfMemory:
      return error(503, "out_of_memory", "Out of memory; try again");
    case TickResult::ReadFailed:
    case TickResult::SaveFailed:
      return error(500, "io_error", "Could not read or write the Ticks file");
  }
  const Habit* saved = list.find(id);
  if (!saved) return error(500, "io_error", "Saved, but could not read the Habit back");
  return {200, habitHistoryJson(*saved, book, ctx)};
}

Response create(HabitList& list, std::string_view body, int64_t now, uint32_t random) {
  Response out;
  if (!records::api::checkBody(body, out) || notReady(list, out)) return out;
  std::optional<std::string> title;
  LinkRequest req;
  if (!readTitle(body, true, title, out) || !readLink(body, req, out)) return out;
  if (req.link != Link::None && !req.amountSent) return error(400, "bad_link", "A link needs an amount");
  std::string id;
  const R r = list.add(*title, req.link, static_cast<uint32_t>(req.amount), now, random, &id);
  if (r != R::Ok) return failure(r);
  const Habit* h = list.find(id);
  if (!h) return error(500, "io_error", "Saved, but could not read the Habit back");
  return {201, habitJson(*h)};
}

Response update(HabitList& list, std::string_view idView, std::string_view body, int64_t now) {
  Response out;
  if (!records::api::checkBody(body, out) || notReady(list, out)) return out;
  const std::string id(idView);
  HabitEdit edit;
  LinkRequest req;
  int64_t clientUpdated = 0;
  if (!readTitle(body, false, edit.title, out) || !readLink(body, req, out) ||
      !readClientUpdated(body, clientUpdated, out)) {
    return out;
  }
  const bool touchesLink = req.linkSent || req.amountSent;
  if (!edit.title && !touchesLink) return error(400, "no_changes", "Nothing to change: send title, link or amount");
  const Habit* h = list.find(id);
  if (!h) return error(404, "not_found", "No such Habit");
  if (h->version > kSchemaVersion) return failure(R::NewerSchema);
  if (clientUpdated > 0 && records::api::isStale(clientUpdated, h->updated)) {
    return error(409, "stale", "A newer save already exists", currentMember(*h));
  }
  if (req.amountSent && !req.linkSent && h->link == Link::None) {
    return error(400, "bad_link", "An amount needs a link: send \"link\" too");
  }
  if (touchesLink) {
    // A missing "link" keeps the stored link ("amount" alone changes its amount). A missing "amount" keeps the
    // stored amount only while the link stays the same; a new link needs its own amount.
    edit.setLink = true;
    edit.link = req.linkSent ? req.link : h->link;
    edit.amount = req.amountSent ? static_cast<uint32_t>(req.amount) : (edit.link == h->link ? h->amount : 0);
    if (edit.link == Link::None) edit.amount = 0;
    if (!validLink(edit.link, edit.amount)) return failure(R::BadLink);
  }
  const int64_t stamp = records::api::stampFor(clientUpdated, now, h->updated);
  const R r = list.update(id, edit, stamp);
  if (r != R::Ok) return failure(r);
  const Habit* saved = list.find(id);
  if (!saved) return error(500, "io_error", "Saved, but could not read the Habit back");
  return {200, habitJson(*saved)};
}

Response remove(HabitList& list, std::string_view idView, int64_t clientUpdated, int64_t now) {
  Response out;
  if (notReady(list, out)) return out;
  const std::string id(idView);
  if (clientUpdated != 0 && !records::api::clientUpdatedValid(clientUpdated)) {
    return error(400, "bad_u", "u must be an updated time in UTC epoch seconds");
  }
  const Habit* h = list.find(id);
  if (!h) return error(404, "not_found", "No such Habit");
  if (h->version > kSchemaVersion) return failure(R::NewerSchema);
  if (clientUpdated > 0 && records::api::isStale(clientUpdated, h->updated)) {
    return error(409, "stale", "A newer save already exists", currentMember(*h));
  }
  const int64_t stamp = records::api::stampFor(clientUpdated, now, h->updated);
  const R r = list.remove(id, stamp);
  if (r != R::Ok) return failure(r);
  return {200, "{\"deleted\":true,\"id\":" + records::quoteString(id) + "}"};
}

}  // namespace habits::api
