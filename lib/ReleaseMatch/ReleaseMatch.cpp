#include "ReleaseMatch.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

struct Version {
  unsigned major = 0;
  unsigned minor = 0;
  unsigned patch = 0;
  bool hasSuffix = false;
  bool isRc = false;  // suffix is exactly "-rc<N>"
  unsigned rc = 0;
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
    if (p[0] == '-' && p[1] == 'r' && p[2] == 'c') {
      const char* q = p + 3;
      unsigned n = 0;
      if (readNumber(q, n) && *q == '\0') {
        v.isRc = true;
        v.rc = n;
      }
    }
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
  if (!latest.hasSuffix) return current.hasSuffix;
  // An RC is newer only than a lower RC of the same numbers; never than a plain or dev build.
  if (latest.isRc && current.isRc) return latest.rc > current.rc;
  return false;
}

bool isPreRelease(const char* tag) {
  Version v;
  return parse(tag, v) && v.hasSuffix && v.text[strcspn(v.text, "-+")] == '-';
}

int pickNewer(const char* a, const char* b, const char* running) {
  const bool aNewer = isNewer(a, running);
  const bool bNewer = isNewer(b, running);
  if (aNewer && bNewer) return isNewer(b, a) ? 1 : 0;
  if (aNewer) return 0;
  if (bNewer) return 1;
  return -1;
}

namespace {

// Days from 1970-01-01 to a proleptic Gregorian date (Howard Hinnant's days_from_civil).
long daysFromCivil(int y, const unsigned m, const unsigned d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<long>(doe) - 719468;
}

}  // namespace

bool parseHttpDate(const char* date, long long& epochOut) {
  if (date == nullptr) return false;
  char month[4] = {};
  int day = 0;
  int year = 0;
  int hour = 0;
  int minute = 0;
  int second = 0;
  // IMF-fixdate, the form RFC 9110 requires senders to use: "Sun, 06 Nov 1994 08:49:37 GMT".
  if (sscanf(date, "%*3s, %d %3s %d %d:%d:%d", &day, month, &year, &hour, &minute, &second) != 6) return false;
  static const char* const MONTHS = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char* found = strlen(month) == 3 ? strstr(MONTHS, month) : nullptr;
  if (found == nullptr || (found - MONTHS) % 3 != 0) return false;
  if (day < 1 || day > 31 || hour > 23 || minute > 59 || second > 60) return false;
  const unsigned m = static_cast<unsigned>((found - MONTHS) / 3 + 1);
  epochOut = static_cast<long long>(daysFromCivil(year, m, static_cast<unsigned>(day))) * 86400 + hour * 3600 +
             minute * 60 + second;
  return true;
}

int rateLimitWaitMinutes(const int status, const char* remaining, const char* reset, const char* date) {
  if (status != 403 && status != 429) return -1;
  if (remaining == nullptr || strcmp(remaining, "0") != 0) return -1;  // a real 403, not the rate limit
  constexpr int UNKNOWN_WAIT = 60;                                     // the limit's window
  long long now = 0;
  char* end = nullptr;
  const long long resetAt = reset != nullptr ? strtoll(reset, &end, 10) : 0;
  if (reset == nullptr || end == reset || !parseHttpDate(date, now)) return UNKNOWN_WAIT;
  const long long wait = resetAt - now;
  if (wait <= 0) return 1;
  const long long minutes = (wait + 59) / 60;
  return minutes > UNKNOWN_WAIT ? UNKNOWN_WAIT : static_cast<int>(minutes);
}

const char* repoEndpoint() { return "https://api.github.com/repos/Jonathan0823/flyleaf"; }

const char* releaseEndpoint(bool includePreReleases) {
  // /releases/latest skips pre-releases and drafts; the list endpoint is newest first and
  // includes pre-releases (drafts are not visible to anonymous callers).
  return includePreReleases ? "https://api.github.com/repos/Jonathan0823/flyleaf/releases?per_page=1"
                            : "https://api.github.com/repos/Jonathan0823/flyleaf/releases/latest";
}

}  // namespace release_match
