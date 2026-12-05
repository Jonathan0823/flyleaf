#include "ReleaseMatch.h"

#include <cstring>

namespace {

struct Version {
  unsigned major = 0;
  unsigned minor = 0;
  unsigned patch = 0;
  bool hasSuffix = false;
  const char* text = nullptr;  // the version without a leading 'v'
};

// Reads one run of 1 to 9 digits. False when there is none or it is too long.
bool readNumber(const char*& p, unsigned& out) {
  unsigned value = 0;
  int digits = 0;
  while (*p >= '0' && *p <= '9') {
    if (++digits > 9) return false;
    value = value * 10 + static_cast<unsigned>(*p - '0');
    ++p;
  }
  if (digits == 0) return false;
  out = value;
  return true;
}

bool parse(const char* s, Version& v) {
  if (s == nullptr) return false;
  if (*s == 'v') ++s;
  v.text = s;
  const char* p = s;
  if (!readNumber(p, v.major) || *p++ != '.') return false;
  if (!readNumber(p, v.minor) || *p++ != '.') return false;
  if (!readNumber(p, v.patch)) return false;
  if (*p == '\0') {
    v.hasSuffix = false;
    return true;
  }
  if ((*p == '-' || *p == '+') && p[1] != '\0') {
    v.hasSuffix = true;
    return true;
  }
  return false;
}

}  // namespace

namespace release_match {

bool assetName(const char* tag, const char* board, size_t boardLen, char* out, size_t cap) {
  if (out == nullptr || cap == 0) return false;
  out[0] = '\0';
  Version v;
  if (!parse(tag, v) || board == nullptr || boardLen == 0) return false;

  static constexpr char prefix[] = "flyleaf-";
  static constexpr char ext[] = ".bin";
  const size_t versionLen = strlen(v.text);
  const size_t total = (sizeof(prefix) - 1) + versionLen + 1 + boardLen + (sizeof(ext) - 1);
  if (total + 1 > cap) return false;

  char* w = out;
  memcpy(w, prefix, sizeof(prefix) - 1);
  w += sizeof(prefix) - 1;
  memcpy(w, v.text, versionLen);
  w += versionLen;
  *w++ = '-';
  memcpy(w, board, boardLen);
  w += boardLen;
  memcpy(w, ext, sizeof(ext));  // includes the terminator
  return true;
}

bool isNewer(const char* tag, const char* running) {
  Version latest;
  Version current;
  if (!parse(tag, latest) || !parse(running, current)) return false;

  if (latest.major != current.major) return latest.major > current.major;
  if (latest.minor != current.minor) return latest.minor > current.minor;
  if (latest.patch != current.patch) return latest.patch > current.patch;
  return !latest.hasSuffix && current.hasSuffix;
}

}  // namespace release_match
