#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "TaskList.h"
#include "records/RecordApi.h"

// The JSON API for Tasks (/api/tasks): validation, merge and the JSON shapes. Pure: no firmware
// headers, host-tested in test/tasks. CrossPointWebServer only loads a TaskList per request,
// calls one of these and sends the answer.
//
// Task JSON:
// {"id","title","due":"YYYY-MM-DD"|null,"rep":{"every":N}|{"wd":[0,3]}|{"md":31}|null,"done","doneAt","tickUndoable","pinned",
//             "created","updated","version","readOnly"}. "tickUndoable" is true for a recurring Task whose last tick
// still stands (no edit to its due date or rule since); with doneAt's Day it tells a Task ticked today. "readOnly" is
// true for a Task written by newer firmware: it is returned but can't be edited or deleted (403 newer_schema). Bodies:
// create {"title"(required),"due"?,"rep"?,"pinned"?}; update any of {"title","due"(null clears), "rep"(null
// clears),"pinned","done"} ("done":true on a recurring Task rolls its due date forward) plus "u" (the save's updated
// time, UTC epoch seconds; optional). Last write wins by updated time: a save whose "u" is older than the stored Task
// answers 409 "stale" with the current Task and changes nothing.
namespace tasks::api {

using records::api::Response;

std::string taskJson(const Task& task);

// {"tasks":[...]} in pieces (up to 500 Tasks: too big to build as one string). The sink gets the
// pieces in order.
void listJson(const TaskList& list, const std::function<void(std::string_view)>& sink);

// 201 + the new Task; 400 bad input; 409 cap_reached; 413 too_large; 5xx storage.
// `ctx` is today's Day (invalid without a clock): a rule on a Task without a due date and done:true on a
// recurring Task need it (409 no_clock otherwise).
Response create(TaskList& list, std::string_view body, int64_t now, uint32_t random,
                const DayContext& ctx = DayContext{});
// 200 + the updated Task; 400 / 403 newer_schema / 404 / 409 stale or cap_reached / 413 / 5xx.
Response update(TaskList& list, std::string_view id, std::string_view body, int64_t now,
                const DayContext& ctx = DayContext{});
// 200 {"deleted":true,"id"}; `clientUpdated` is the optional "u" (0 = none).
Response remove(TaskList& list, std::string_view id, int64_t clientUpdated, int64_t now);

}  // namespace tasks::api
