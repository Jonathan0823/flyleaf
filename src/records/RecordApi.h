#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "JsonLine.h"

// Building blocks shared by the web API of every editable Record type (/api/tasks, /api/habits).
// Pure: no firmware headers. The type's own module (tasks/TaskApi) does the validation and the
// merge; CrossPointWebServer only moves bytes. See /api pattern notes in docs (web-api).
namespace records::api {

// What a handler answers: an HTTP status and a JSON body.
struct Response {
  int status = 200;
  std::string body;
};

constexpr size_t kMaxBodyBytes = 4096;  // a request body over this is refused (413)

// {"error":"<code>","message":"<text>"[,<extraMembers>]}. `extraMembers` is raw JSON members
// without braces (e.g. "\"task\":{...}"), or empty.
Response error(int status, std::string_view code, std::string_view message, std::string_view extraMembers = {});

// 409 no_clock, the same for every Record type that needs the device clock.
inline Response noClockError() { return error(409, "no_clock", "Set the device clock first"); }

// Checks a request body: size cap, then one complete JSON object. Returns false with the error
// to send when it is not.
bool checkBody(std::string_view body, Response& errorOut);

// Reading one member of the body. Null covers an explicit JSON null; WrongType a value of another type.
enum class Get { Missing, Ok, Null, WrongType };
Get getString(std::string_view body, std::string_view key, std::string& out);
Get getBool(std::string_view body, std::string_view key, bool& out);
Get getInt(std::string_view body, std::string_view key, int64_t& out);

// "u": the save's updated time. 0 = not sent. False = bad input (400 bad_u, `out` filled).
bool readClientUpdated(std::string_view body, int64_t& u, Response& out);

// "title": a string without NUL that `clean` (the type's title cleaner) leaves non-empty. Missing is fine unless
// `required`. False = bad input (400 bad_title, `out` filled).
bool readTitle(std::string_view body, bool required, std::string (*clean)(std::string_view),
               std::optional<std::string>& title, Response& out);

// Last write wins, by updated time. A save carries its own updated time ("u", UTC epoch seconds);
// a save older than the stored Record loses. Equal times: the later arrival wins.
constexpr int64_t kMaxClientUpdated = 4102444800;  // 2100-01-01; anything later is a broken client clock
inline bool clientUpdatedValid(int64_t u) { return u > 0 && u <= kMaxClientUpdated; }
inline bool isStale(int64_t clientUpdated, int64_t storedUpdated) { return clientUpdated < storedUpdated; }
// The updated time to store: the client's when it sent one, else the device clock, never older than
// the stored Record (the clock may be unset: 0).
inline int64_t stampFor(int64_t clientUpdated, int64_t deviceNow, int64_t storedUpdated) {
  if (clientUpdated > 0) return clientUpdated;
  return deviceNow > storedUpdated ? deviceNow : storedUpdated;
}

}  // namespace records::api
