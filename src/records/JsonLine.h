#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Minimal single-line JSON object helpers for Records (docs/adr/0001). Pure: no
// firmware headers. Only top-level members are read; nested values are skipped
// whole, so fields added by newer firmware pass through untouched.
namespace records {

// `value` as a JSON string literal, quotes included (control characters escaped).
std::string quoteString(std::string_view value);

// Builds one JSON object on one line. Keys are plain ASCII names (not escaped).
class LineWriter {
 public:
  LineWriter();
  LineWriter& str(const char* key, std::string_view value);
  LineWriter& num(const char* key, int64_t value);
  LineWriter& boolean(const char* key, bool value);
  // `json` must already be valid JSON (number, string, object ...).
  LineWriter& raw(const char* key, std::string_view json);
  // Closed object without a trailing newline.
  std::string finish() const;

 private:
  void key(const char* name);
  std::string out;
  bool first = true;
};

struct Member {
  std::string_view key;    // between the quotes, still escaped
  std::string_view value;  // raw JSON text of the value
};

// True when `line` is exactly one complete JSON object; fills its top-level
// members. A torn (cut-off) line returns false.
bool scanObject(std::string_view line, std::vector<Member>& members);
// True when a Member's raw (still escaped) name decodes to `key` (the escaped form of "u" is "u").
bool keyIs(std::string_view rawKey, std::string_view key);
inline bool isCompleteObject(std::string_view line) {
  std::vector<Member> m;
  return scanObject(line, m);
}

// Top-level lookups. False when the line is not an object, the key is missing
// or the value has another type.
bool fieldRaw(std::string_view line, std::string_view key, std::string_view& raw);
bool fieldString(std::string_view line, std::string_view key, std::string& out);
bool fieldInt(std::string_view line, std::string_view key, int64_t& out);
bool fieldBool(std::string_view line, std::string_view key, bool& out);

// Copy of `line` with the given top-level members replaced (or appended when
// absent). Values are raw JSON. Other members are copied byte for byte. Returns
// an empty string when `line` is not a complete object.
std::string setFields(std::string_view line, const std::vector<std::pair<std::string, std::string>>& fields);

// At most `maxBytes` of `s`, cut on a UTF-8 boundary.
std::string truncateUtf8(std::string_view s, size_t maxBytes);

}  // namespace records
