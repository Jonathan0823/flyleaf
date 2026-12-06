#include "JsonLine.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>

namespace records {

namespace {

void skipWs(std::string_view s, size_t& i) {
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
}

// i at the opening quote; leaves i after the closing quote. Content excludes the quotes.
bool scanString(std::string_view s, size_t& i, std::string_view& content) {
  if (i >= s.size() || s[i] != '"') return false;
  const size_t start = ++i;
  while (i < s.size()) {
    if (s[i] == '\\') {
      i += 2;
      continue;
    }
    if (s[i] == '"') {
      content = s.substr(start, i - start);
      i++;
      return true;
    }
    i++;
  }
  return false;
}

// true, false, null or something number-shaped (digits with an optional sign, dot and exponent).
bool isScalarToken(std::string_view t) {
  if (t == "true" || t == "false" || t == "null") return true;
  const bool digit = std::any_of(t.begin(), t.end(), [](char c) { return c >= '0' && c <= '9'; });
  const bool shaped = std::all_of(t.begin(), t.end(), [](char c) {
    return (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E';
  });
  return digit && shaped;
}

bool scanValue(std::string_view s, size_t& i, std::string_view& value) {
  const size_t start = i;
  if (i >= s.size()) return false;
  if (s[i] == '"') {
    std::string_view ignored;
    if (!scanString(s, i, ignored)) return false;
  } else if (s[i] == '{' || s[i] == '[') {
    std::string open;  // the closers still expected, innermost last
    while (i < s.size()) {
      const char c = s[i];
      if (c == '"') {
        std::string_view ignored;
        if (!scanString(s, i, ignored)) return false;
        continue;
      }
      if (c == '{' || c == '[') open += (c == '{' ? '}' : ']');
      if (c == '}' || c == ']') {
        if (open.empty() || open.back() != c) return false;
        open.pop_back();
      }
      i++;
      if (open.empty()) break;
    }
    if (!open.empty()) return false;
  } else {
    while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n') {
      i++;
    }
    if (i == start || !isScalarToken(s.substr(start, i - start))) return false;
  }
  value = s.substr(start, i - start);
  return true;
}

void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

bool hex4(std::string_view s, size_t at, uint32_t& out) {
  if (at + 4 > s.size()) return false;
  uint32_t v = 0;
  for (size_t k = 0; k < 4; k++) {
    const char c = s[at + k];
    v <<= 4;
    if (c >= '0' && c <= '9')
      v |= static_cast<uint32_t>(c - '0');
    else if (c >= 'a' && c <= 'f')
      v |= static_cast<uint32_t>(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F')
      v |= static_cast<uint32_t>(c - 'A' + 10);
    else
      return false;
  }
  out = v;
  return true;
}

bool unescape(std::string_view in, std::string& out) {
  out.clear();
  for (size_t i = 0; i < in.size(); i++) {
    if (in[i] != '\\') {
      out += in[i];
      continue;
    }
    if (++i >= in.size()) return false;
    switch (in[i]) {
      case '"':
        out += '"';
        break;
      case '\\':
        out += '\\';
        break;
      case '/':
        out += '/';
        break;
      case 'n':
        out += '\n';
        break;
      case 'r':
        out += '\r';
        break;
      case 't':
        out += '\t';
        break;
      case 'b':
        out += '\b';
        break;
      case 'f':
        out += '\f';
        break;
      case 'u': {
        uint32_t cp = 0;
        if (!hex4(in, i + 1, cp)) return false;
        i += 4;
        if (cp >= 0xD800 && cp < 0xDC00) {
          uint32_t lo = 0;
          if (i + 6 < in.size() + 0 && in[i + 1] == '\\' && in[i + 2] == 'u' && hex4(in, i + 3, lo) && lo >= 0xDC00 &&
              lo < 0xE000) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            i += 6;
          } else {
            return false;
          }
        }
        appendUtf8(out, cp);
        break;
      }
      default:
        return false;
    }
  }
  return true;
}

}  // namespace

LineWriter::LineWriter() : out("{") {}

void LineWriter::key(const char* name) {
  if (!first) out += ',';
  first = false;
  out += '"';
  out += name;
  out += "\":";
}

std::string quoteString(std::string_view value) {
  std::string out;
  out += '"';
  for (const char c : value) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char buf[8];
          snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
          out += buf;
        } else {
          out += c;
        }
    }
  }
  out += '"';
  return out;
}

LineWriter& LineWriter::str(const char* k, std::string_view value) {
  key(k);
  out += quoteString(value);
  return *this;
}

LineWriter& LineWriter::num(const char* k, int64_t value) {
  key(k);
  out += std::to_string(value);
  return *this;
}

LineWriter& LineWriter::boolean(const char* k, bool value) {
  key(k);
  out += value ? "true" : "false";
  return *this;
}

LineWriter& LineWriter::raw(const char* k, std::string_view json) {
  key(k);
  out.append(json);
  return *this;
}

std::string LineWriter::finish() const { return out + "}"; }

bool scanObject(std::string_view line, std::vector<Member>& members) {
  members.clear();
  members.reserve(16);  // a Record has about a dozen members: one allocation instead of several regrowths
  size_t i = 0;
  skipWs(line, i);
  if (i >= line.size() || line[i] != '{') return false;
  i++;
  skipWs(line, i);
  if (i < line.size() && line[i] == '}') {
    i++;
  } else {
    while (true) {
      skipWs(line, i);
      Member m;
      if (!scanString(line, i, m.key)) return false;
      skipWs(line, i);
      if (i >= line.size() || line[i] != ':') return false;
      i++;
      skipWs(line, i);
      if (!scanValue(line, i, m.value)) return false;
      members.push_back(m);
      skipWs(line, i);
      if (i >= line.size()) return false;
      if (line[i] == ',') {
        i++;
        continue;
      }
      if (line[i] == '}') {
        i++;
        break;
      }
      return false;
    }
  }
  skipWs(line, i);
  return i == line.size();
}

namespace {
// A member name matches by its decoded text (the escaped form of "u" is "u").
bool keyIs(std::string_view rawKey, std::string_view key) {
  if (rawKey.find('\\') == std::string_view::npos) return rawKey == key;
  std::string decoded;
  return unescape(rawKey, decoded) && decoded == key;
}
}  // namespace

bool fieldRaw(std::string_view line, std::string_view key, std::string_view& raw) {
  std::vector<Member> members;
  if (!scanObject(line, members)) return false;
  const auto it = std::find_if(members.begin(), members.end(), [&](const Member& m) { return keyIs(m.key, key); });
  if (it == members.end()) return false;
  raw = it->value;
  return true;
}

bool fieldString(std::string_view line, std::string_view key, std::string& out) {
  std::string_view raw;
  if (!fieldRaw(line, key, raw) || raw.size() < 2 || raw.front() != '"') return false;
  return unescape(raw.substr(1, raw.size() - 2), out);
}

bool fieldInt(std::string_view line, std::string_view key, int64_t& out) {
  std::string_view raw;
  if (!fieldRaw(line, key, raw) || raw.empty() || raw.size() > 20) return false;
  size_t i = raw[0] == '-' ? 1 : 0;
  if (i == raw.size()) return false;
  if (std::any_of(raw.begin() + static_cast<std::ptrdiff_t>(i), raw.end(), [](char c) { return c < '0' || c > '9'; })) {
    return false;
  }
  const std::string copy(raw);
  errno = 0;
  const long long parsed = strtoll(copy.c_str(), nullptr, 10);
  if (errno == ERANGE) return false;  // not representable: don't hand back a saturated value
  out = parsed;
  return true;
}

bool fieldBool(std::string_view line, std::string_view key, bool& out) {
  std::string_view raw;
  if (!fieldRaw(line, key, raw)) return false;
  if (raw == "true")
    out = true;
  else if (raw == "false")
    out = false;
  else
    return false;
  return true;
}

std::string setFields(std::string_view line, const std::vector<std::pair<std::string, std::string>>& fields) {
  std::vector<Member> members;
  if (!scanObject(line, members)) return std::string();
  std::string out = "{";
  bool first = true;
  auto add = [&](std::string_view k, std::string_view v) {
    if (!first) out += ',';
    first = false;
    out += '"';
    out.append(k);
    out += "\":";
    out.append(v);
  };
  std::vector<bool> used(fields.size(), false);
  for (const Member& m : members) {
    const auto it = std::find_if(fields.begin(), fields.end(), [&](const auto& f) { return keyIs(m.key, f.first); });
    if (it == fields.end()) {
      add(m.key, m.value);
    } else {
      add(m.key, it->second);
      used[static_cast<size_t>(it - fields.begin())] = true;
    }
  }
  for (size_t f = 0; f < fields.size(); f++) {
    if (!used[f]) add(fields[f].first, fields[f].second);
  }
  return out + "}";
}

std::string truncateUtf8(std::string_view s, size_t maxBytes) {
  if (s.size() <= maxBytes) return std::string(s);
  size_t n = maxBytes;
  while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--;
  return std::string(s.substr(0, n));
}

}  // namespace records
