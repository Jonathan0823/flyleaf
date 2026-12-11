#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "HabitList.h"
#include "HabitTicker.h"
#include "records/RecordApi.h"

// The JSON API for Habits (/api/habits), same pattern as tasks/TaskApi: validation, merge and the JSON
// shapes. Pure and host-tested in test/habits; CrossPointWebServer only loads a HabitList per request,
// calls one of these and sends the answer. Habits are set up here and ticked on the device.
//
// Habit JSON: {"id","title","link":"read"|"focus"|null,"amount":<n>|null,"best","created","updated",
//              "version","readOnly"}. "readOnly" is true for a Habit written by newer firmware (403 on edit).
// Bodies: create {"title"(required),"link"?,"amount"?}; update any of {"title","link"(null clears),"amount"}
// plus "u" (the save's updated time, UTC epoch seconds; optional). A link needs an amount: 1..600 minutes
// for "read", 1..20 sessions for "focus". Last write wins by updated time (409 "stale"). The 21st Habit
// answers 409 "cap_reached".
//
// History (#152): the list is {"day":"YYYY-MM-DD"|null,"habits":[...]}, "day" being the device's Day (null while
// the clock is unset). Each Habit also carries "week" (the last 7 Days, oldest first, ending today: true = Ticked)
// and "streak" (the current streak, counted like the device's Habit calendar); "best" is the stored best. Without
// a date "week" is all false and "streak" 0. POST /api/habits/tick?id= takes {"on":true|false[,"day":"YYYY-MM-DD"]}
// and ticks or unticks TODAY only (any other "day": 400 "bad_day"). It answers with the Habit's JSON.
namespace habits::api {

using records::api::Response;

std::string habitJson(const Habit& habit);
// The Habit's JSON plus "week" and "streak" read from `book` (Ticks load one month at a time).
std::string habitHistoryJson(const Habit& habit, TickBook& book, const tasks::DayContext& ctx);
void listJson(const HabitList& list, TickBook& book, const tasks::DayContext& ctx,
              const std::function<void(std::string_view)>& sink);

// Ticks (on) or unticks (off) today. Goes through habits::setTick, so a Linked Habit's undone automatic Tick holds.
Response tick(HabitList& list, TickBook& book, std::string_view id, std::string_view body, const tasks::DayContext& ctx,
              uint32_t random);

Response create(HabitList& list, std::string_view body, int64_t now, uint32_t random);
Response update(HabitList& list, std::string_view id, std::string_view body, int64_t now);
Response remove(HabitList& list, std::string_view id, int64_t clientUpdated, int64_t now);

}  // namespace habits::api
