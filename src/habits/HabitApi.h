#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "HabitList.h"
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
namespace habits::api {

using records::api::Response;

std::string habitJson(const Habit& habit);
void listJson(const HabitList& list, const std::function<void(std::string_view)>& sink);

Response create(HabitList& list, std::string_view body, int64_t now, uint32_t random);
Response update(HabitList& list, std::string_view id, std::string_view body, int64_t now);
Response remove(HabitList& list, std::string_view id, int64_t clientUpdated, int64_t now);

}  // namespace habits::api
