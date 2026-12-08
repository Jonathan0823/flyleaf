#include "TaskApi.h"

namespace tasks::api {

using records::api::error;
using records::api::Get;

namespace {

using R = TaskList::Result;

std::string joinMembers(const Task& t) { return "\"task\":" + taskJson(t); }

// Storage / rule failures, one mapping for every endpoint.
Response failure(R r) {
  switch (r) {
    case R::BadTitle:
      return error(400, "bad_title", "Title is empty");
    case R::CapReached:
      return error(409, "cap_reached", "Too many open Tasks");
    case R::NoClock:
      return error(409, "no_clock", "Set the device clock first");
    case R::NotFound:
      return error(404, "not_found", "No such Task");
    case R::NewerSchema:
      return error(403, "newer_schema", "Written by newer firmware: read-only");
    case R::TooLarge:
      return error(413, "too_large", "Task is too large");
    case R::OutOfMemory:
      return error(503, "out_of_memory", "Out of memory; try again");
    case R::Ok:
    case R::IoError:
      break;
  }
  return error(500, "io_error", "Could not read or write the Tasks file");
}

bool notReady(const TaskList& list, Response& out) {
  if (list.loaded()) return false;
  out = error(500, "io_error", "Could not read the Tasks file");
  return true;
}

// Reads "due": null or "" clears, a "YYYY-MM-DD" sets. False = bad input (response filled).
bool readDue(std::string_view body, bool& present, bool& hasDue, int64_t& day, Response& out) {
  std::string text;
  const Get g = records::api::getString(body, "due", text);
  present = g != Get::Missing;
  hasDue = false;
  if (g == Get::Missing || g == Get::Null) return true;
  if (g == Get::WrongType) {
    out = error(400, "bad_due", "due must be a YYYY-MM-DD string or null");
    return false;
  }
  if (text.empty()) return true;
  if (!parseDay(text, day)) {
    out = error(400, "bad_due", "due must be a valid YYYY-MM-DD date");
    return false;
  }
  hasDue = true;
  return true;
}

bool readBool(std::string_view body, const char* key, std::optional<bool>& out, Response& resp) {
  bool v = false;
  const Get g = records::api::getBool(body, key, v);
  if (g == Get::Missing) return true;
  if (g != Get::Ok) {
    resp = error(400, std::string("bad_") + key, std::string(key) + " must be true or false");
    return false;
  }
  out = v;
  return true;
}

// "u": the save's updated time. 0 = not sent. False = bad input.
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
  std::string clean = cleanTitle(text);
  if (clean.empty()) {
    out = error(400, "bad_title", "Title is empty");
    return false;
  }
  title = std::move(clean);
  return true;
}

// "rep": null clears (an inactive rule), an object sets. False = bad input (response filled).
bool readRep(std::string_view body, std::optional<RepeatRule>& rep, Response& out) {
  std::string_view raw;
  if (!records::fieldRaw(body, "rep", raw)) return true;
  while (!raw.empty() && (raw.front() == ' ' || raw.front() == '\t' || raw.front() == '\n' || raw.front() == '\r')) {
    raw.remove_prefix(1);
  }
  while (!raw.empty() && (raw.back() == ' ' || raw.back() == '\t' || raw.back() == '\n' || raw.back() == '\r')) {
    raw.remove_suffix(1);
  }
  if (raw == "null") {
    rep = RepeatRule{};
    return true;
  }
  RepeatRule rule;
  if (raw.empty() || raw.front() != '{' || !parseRepeat(raw, rule)) {
    out = error(400, "bad_rep", "rep must be null or one of {\"every\":1-365}, {\"wd\":[0-6,...]}, {\"md\":1-31}");
    return false;
  }
  rep = rule;
  return true;
}

}  // namespace

std::string taskJson(const Task& t) {
  records::LineWriter w;
  w.str("id", std::string_view(t.id)).str("title", std::string_view(t.title));
  if (t.hasDue) {
    w.str("due", formatDay(t.due));
  } else {
    w.raw("due", "null");
  }
  if (t.rep.active()) {
    w.raw("rep", repeatJson(t.rep));
  } else {
    w.raw("rep", "null");
  }
  w.boolean("done", t.done)
      .num("doneAt", t.doneAt)
      .boolean("pinned", t.pinned)
      .num("created", t.created)
      .num("updated", t.updated)
      .num("version", t.version)
      .boolean("readOnly", t.version > kSchemaVersion);
  return w.finish();
}

void listJson(const TaskList& list, const std::function<void(std::string_view)>& sink) {
  sink("{\"tasks\":[");
  bool first = true;
  for (const Task& t : list.tasks()) {
    if (!first) sink(",");
    first = false;
    sink(taskJson(t));
  }
  sink("]}");
}

Response create(TaskList& list, std::string_view body, int64_t now, uint32_t random, const DayContext& ctx) {
  Response out;
  if (!records::api::checkBody(body, out) || notReady(list, out)) return out;
  std::optional<std::string> title;
  bool hasDue = false;
  bool duePresent = false;
  int64_t day = 0;
  std::optional<bool> pinned;
  std::optional<RepeatRule> rep;
  if (!readTitle(body, true, title, out) || !readDue(body, duePresent, hasDue, day, out) ||
      !readBool(body, "pinned", pinned, out) || !readRep(body, rep, out)) {
    return out;
  }
  const bool recurring = rep && rep->active();
  if (recurring && !hasDue && !ctx.valid) return failure(R::NoClock);  // the first due date needs today
  std::string id;
  const R r = list.add(*title, hasDue, day, pinned.value_or(false), now, random, &id);
  if (r != R::Ok) return failure(r);
  if (recurring) {
    TaskEdit edit;
    edit.rep = rep;
    const R ur = list.update(id, edit, now, ctx);
    if (ur != R::Ok) {
      list.remove(id, now);  // no half-made Task: a rule that can't be saved fails the whole create
      return failure(ur);
    }
  }
  const Task* t = list.find(id);
  if (!t) return error(500, "io_error", "Saved, but could not read the Task back");
  return {201, taskJson(*t)};
}

Response update(TaskList& list, std::string_view idView, std::string_view body, int64_t now, const DayContext& ctx) {
  Response out;
  if (!records::api::checkBody(body, out) || notReady(list, out)) return out;
  const std::string id(idView);  // the list rebuilds its cache on a change: don't hold references
  TaskEdit edit;
  int64_t clientUpdated = 0;
  bool duePresent = false;
  if (!readTitle(body, false, edit.title, out) || !readDue(body, duePresent, edit.hasDue, edit.due, out) ||
      !readBool(body, "pinned", edit.pinned, out) || !readBool(body, "done", edit.done, out) ||
      !readRep(body, edit.rep, out) || !readClientUpdated(body, clientUpdated, out)) {
    return out;
  }
  edit.setDue = duePresent;
  if (!edit.title && !edit.setDue && !edit.pinned && !edit.done && !edit.rep) {
    return error(400, "no_changes", "Nothing to change: send title, due, rep, pinned or done");
  }
  const Task* t = list.find(id);
  if (!t) return error(404, "not_found", "No such Task");
  if (t->version > kSchemaVersion) return failure(R::NewerSchema);
  if (clientUpdated > 0 && records::api::isStale(clientUpdated, t->updated)) {
    return error(409, "stale", "A newer save already exists", joinMembers(*t));
  }
  const int64_t stamp = records::api::stampFor(clientUpdated, now, t->updated);
  const R r = list.update(id, edit, stamp, ctx);
  if (r != R::Ok) return failure(r);
  const Task* saved = list.find(id);
  if (!saved) return error(500, "io_error", "Saved, but could not read the Task back");
  return {200, taskJson(*saved)};
}

Response remove(TaskList& list, std::string_view idView, int64_t clientUpdated, int64_t now) {
  Response out;
  if (notReady(list, out)) return out;
  const std::string id(idView);
  if (clientUpdated != 0 && !records::api::clientUpdatedValid(clientUpdated)) {
    return error(400, "bad_u", "u must be an updated time in UTC epoch seconds");
  }
  const Task* t = list.find(id);
  if (!t) return error(404, "not_found", "No such Task");
  if (t->version > kSchemaVersion) return failure(R::NewerSchema);
  if (clientUpdated > 0 && records::api::isStale(clientUpdated, t->updated)) {
    return error(409, "stale", "A newer save already exists", joinMembers(*t));
  }
  const int64_t stamp = records::api::stampFor(clientUpdated, now, t->updated);
  const R r = list.remove(id, stamp);
  if (r != R::Ok) return failure(r);
  return {200, "{\"deleted\":true,\"id\":" + records::quoteString(id) + "}"};
}

}  // namespace tasks::api
