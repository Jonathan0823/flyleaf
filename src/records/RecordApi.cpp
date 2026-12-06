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
