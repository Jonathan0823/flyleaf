#include "RecordApi.h"

namespace records::api {

Response error(int status, std::string_view code, std::string_view message, std::string_view extraMembers) {
  std::string body = "{\"error\":" + quoteString(code) + ",\"message\":" + quoteString(message);
  if (!extraMembers.empty()) {
    body += ',';
    body += extraMembers;
  }
  body += '}';
  return {status, std::move(body)};
}

bool readClientUpdated(std::string_view body, int64_t& u, Response& out) {
  u = 0;
  const Get g = getInt(body, "u", u);
  if (g == Get::Missing) return true;
  if (g != Get::Ok || !clientUpdatedValid(u)) {
    out = error(400, "bad_u", "u must be an updated time in UTC epoch seconds");
    return false;
  }
  return true;
}

bool readTitle(std::string_view body, bool required, std::string (*clean)(std::string_view),
               std::optional<std::string>& title, Response& out) {
  std::string text;
  const Get g = getString(body, "title", text);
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
  std::string cleaned = clean(text);
  if (cleaned.empty()) {
    out = error(400, "bad_title", "Title is empty");
    return false;
  }
  title = std::move(cleaned);
  return true;
}

bool checkBody(std::string_view body, Response& errorOut) {
  if (body.size() > kMaxBodyBytes) {
    errorOut = error(413, "too_large", "Request body is too large");
    return false;
  }
  if (!isCompleteObject(body)) {
    errorOut = error(400, "bad_json", "Body must be one JSON object");
    return false;
  }
  return true;
}

namespace {
// Missing / Null, or false when the member has a value that needs a type check.
bool rawState(std::string_view body, std::string_view key, Get& state) {
  std::string_view raw;
  if (!fieldRaw(body, key, raw)) {
    state = Get::Missing;
    return true;
  }
  if (raw == "null") {
    state = Get::Null;
    return true;
  }
  return false;
}
}  // namespace

Get getString(std::string_view body, std::string_view key, std::string& out) {
  Get state;
  if (rawState(body, key, state)) return state;
  return fieldString(body, key, out) ? Get::Ok : Get::WrongType;
}

Get getBool(std::string_view body, std::string_view key, bool& out) {
  Get state;
  if (rawState(body, key, state)) return state;
  return fieldBool(body, key, out) ? Get::Ok : Get::WrongType;
}

Get getInt(std::string_view body, std::string_view key, int64_t& out) {
  Get state;
  if (rawState(body, key, state)) return state;
  return fieldInt(body, key, out) ? Get::Ok : Get::WrongType;
}

}  // namespace records::api
