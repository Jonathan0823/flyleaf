#include "Record.h"

#include "RecordId.h"

namespace records {

LineWriter newRecordWriter(const Header& h) {
  LineWriter w;
  w.str("id", h.id).str("t", h.type).num("v", h.version).num("c", h.created).num("u", h.updated);
  if (h.isDeleted()) w.num("del", h.deleted);
  return w;
}

bool parseHeader(std::string_view line, Header& out) {
  Header h;
  int64_t v = 0;
  if (!fieldString(line, "id", h.id) || !isValidId(h.id)) return false;
  if (!fieldString(line, "t", h.type) || h.type.empty()) return false;
  if (!fieldInt(line, "v", v) || v < 1 || v > 0xFFFF) return false;
  if (!fieldInt(line, "c", h.created) || !fieldInt(line, "u", h.updated)) return false;
  h.version = static_cast<uint32_t>(v);
  std::string_view raw;
  if (fieldRaw(line, "del", raw) && !fieldInt(line, "del", h.deleted)) return false;
  out = std::move(h);
  return true;
}

std::string withDeleted(std::string_view line, int64_t now) {
  const std::string stamp = std::to_string(now);
  return setFields(line, {{"u", stamp}, {"del", stamp}});
}

void utcYearMonth(int64_t utcEpoch, int& year, int& month) {
  // Days since 1970-01-01 to civil date (Howard Hinnant's algorithm).
  int64_t z = (utcEpoch >= 0 ? utcEpoch : utcEpoch - 86399) / 86400 + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(yoe + era * 400) + (m <= 2 ? 1 : 0);
  month = m;
}

}  // namespace records
