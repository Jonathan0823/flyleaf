#include "ExpenseApi.h"

#include <algorithm>
#include <cstdio>
#include <optional>

namespace expenses::api {

using records::api::error;
using records::api::Get;
using records::api::readClientUpdated;

namespace {

using R = ExpenseLog::Result;

constexpr const char* kBadAmountMessage = "amount must be a whole number of minor units from 1 to 999999999";
constexpr const char* kBadCategoryMessage = "cat must be 1 to 24 bytes";

Response failure(R r) {
  switch (r) {
    case R::BadAmount:
      return error(400, "bad_amount", kBadAmountMessage);
    case R::BadCategory:
      return error(400, "bad_cat", kBadCategoryMessage);
    case R::BadDay:
      return error(400, "bad_day", "day must be today or up to 12 months back");
    case R::BadCurrency:
      return error(400, "bad_cur", "cur must be a currency code from the table");
    case R::NoClock:
      return records::api::noClockError();
    case R::NotFound:
      return error(404, "not_found", "No such Expense");
    case R::NewerSchema:
      return error(403, "newer_schema", "Written by newer firmware: read-only");
    case R::TooLarge:
      return error(413, "too_large", "Expense is too large");
    case R::OutOfMemory:
      return error(503, "out_of_memory", "Out of memory; try again");
    case R::Ok:
    case R::IoError:
      break;
  }
  return error(500, "io_error", "Could not read or write the Expenses file");
}

// The members both create and update take. A member left out stays empty.
struct Fields {
  std::optional<int64_t> amount;
  std::optional<std::string> cat;
  std::optional<std::string> note;
  std::optional<int64_t> day;
  std::optional<std::string> cur;  // create only
};

bool readFields(std::string_view body, Fields& f, Response& out) {
  int64_t amount = 0;
  Get g = records::api::getInt(body, "amount", amount);
  if (g == Get::Ok) {
    if (!amountValid(amount)) {
      out = error(400, "bad_amount", kBadAmountMessage);
      return false;
    }
    f.amount = amount;
  } else if (g != Get::Missing) {
    out = error(400, "bad_amount", kBadAmountMessage);
    return false;
  }

  std::string text;
  g = records::api::getString(body, "cat", text);
  if (g == Get::Ok) {
    const std::string_view t = tasks::trimJsonSpace(text);
    if (t.empty() || t.size() > kMaxCategoryBytes || t.find('\0') != std::string_view::npos) {
      out = error(400, "bad_cat", kBadCategoryMessage);
      return false;
    }
    f.cat = std::string(t);
  } else if (g != Get::Missing) {
    out = error(400, "bad_cat", kBadCategoryMessage);
    return false;
  }

  g = records::api::getString(body, "note", text);
  if (g == Get::Ok) {
    const std::string_view t = tasks::trimJsonSpace(text);
    if (t.size() > kMaxNoteBytes || t.find('\0') != std::string_view::npos) {
      out = error(400, "bad_note", "note must be at most 80 bytes");
      return false;
    }
    f.note = std::string(t);
  } else if (g != Get::Missing && g != Get::Null) {
    out = error(400, "bad_note", "note must be text of at most 80 bytes");
    return false;
  } else if (g == Get::Null) {
    f.note = std::string();
  }

  g = records::api::getString(body, "day", text);
  if (g == Get::Ok) {
    int64_t day = 0;
    if (!tasks::parseDay(text, day)) {
      out = error(400, "bad_day", "day must be a valid YYYY-MM-DD date");
      return false;
    }
    f.day = day;
  } else if (g != Get::Missing) {
    out = error(400, "bad_day", "day must be a YYYY-MM-DD string");
    return false;
  }

  g = records::api::getString(body, "cur", text);
  if (g == Get::Ok) {
    if (!isKnownCurrency(text)) {
      out = error(400, "bad_cur", "cur must be a currency code from the table");
      return false;
    }
    f.cur = text;
  } else if (g != Get::Missing && g != Get::Null) {
    out = error(400, "bad_cur", "cur must be a currency code from the table");
    return false;
  }
  return true;
}

// The Expense `id` in the month, or null. Not live in that month: null.
std::optional<Expense> findIn(const ExpenseLog& log, int year, int month, const std::string& id, Response& out) {
  MonthExpenses m;
  if (!log.load(year, month, m)) {
    out = error(500, "io_error", "Could not read the Expenses file");
    return std::nullopt;
  }
  const auto it = std::find_if(m.items.begin(), m.items.end(), [&](const Expense& e) { return id == e.id; });
  if (it != m.items.end()) return std::move(*it);  // moved, not copied: a copy would allocate its text again
  out = error(404, "not_found", "No such Expense");
  return std::nullopt;
}

}  // namespace

std::string expenseJson(const Expense& e) {
  records::LineWriter w;
  w.str("id", std::string_view(e.id))
      .num("amount", e.amount)
      .str("cur", std::string_view(e.cur))
      .raw("fmt", currencyJson(e.cur))
      .str("cat", std::string_view(e.category.data(), e.category.size()))
      .str("note", std::string_view(e.note.data(), e.note.size()))
      .num("at", e.at)
      .str("day", tasks::formatDay(e.day))
      .num("created", e.created)
      .num("updated", e.updated)
      .num("version", e.version)
      .boolean("readOnly", e.version > kSchemaVersion);
  return w.finish();
}

bool parseMonth(std::string_view t, int& year, int& month) {
  if (t.size() != 7 || t[4] != '-') return false;
  int y = 0, m = 0;
  for (size_t i = 0; i < 7; ++i) {
    if (i == 4) continue;
    if (t[i] < '0' || t[i] > '9') return false;
    (i < 4 ? y : m) = (i < 4 ? y : m) * 10 + (t[i] - '0');
  }
  if (y < 1970 || y > 9999 || m < 1 || m > 12) return false;
  year = y;
  month = m;
  return true;
}

void listJson(const MonthExpenses& month, Sink sink, void* context, std::string_view currency) {
  char head[48];
  snprintf(head, sizeof(head), "{\"month\":\"%04d-%02d\",\"currency\":", month.year, month.month);
  sink(context, head);
  sink(context, currencyJson(currency));
  char totals[64];
  snprintf(totals, sizeof(totals), ",\"total\":%lld,\"other\":%d,\"expenses\":[",
           static_cast<long long>(month.total(currency)), month.countOther(currency));
  sink(context, totals);
  bool first = true;
  for (const Expense& e : month.items) {
    if (!first) sink(context, ",");
    first = false;
    sink(context, expenseJson(e));
  }
  sink(context, "]}");
}

Response create(ExpenseLog& log, std::string_view body, const tasks::DayContext& ctx, uint32_t random,
                SavedDay* savedDay, std::string_view currency) {
  Response out;
  Fields f;
  if (!records::api::checkBody(body, out) || !readFields(body, f, out)) return out;
  if (!f.amount) return error(400, "bad_amount", "amount is required");
  if (!f.cat) return error(400, "bad_cat", "cat is required");
  std::string id;
  const R r = log.add(ctx, *f.amount, *f.cat, f.note.value_or(std::string()), random, f.day, &id,
                      f.cur ? std::string_view(*f.cur) : currency);
  if (r != R::Ok) return failure(r);
  const int64_t day = f.day.value_or(ctx.today);
  if (savedDay) *savedDay = {day, day};
  int year = 0, month = 0, dom = 0;
  tasks::civilOfDay(day, year, month, dom);
  const auto saved = findIn(log, year, month, id, out);
  // Saved: a failed read-back must not look like a failure, or the form resubmits a duplicate.
  if (!saved) return {201, "{\"id\":" + records::quoteString(id) + ",\"saved\":true}"};
  return {201, expenseJson(*saved)};
}

Response update(ExpenseLog& log, int year, int month, std::string_view idView, std::string_view body,
                const tasks::DayContext& ctx, SavedDay* savedDay) {
  Response out;
  Fields f;
  int64_t clientUpdated = 0;
  if (!records::api::checkBody(body, out) || !readFields(body, f, out) ||
      !readClientUpdated(body, clientUpdated, out)) {
    return out;
  }
  if (!f.amount && !f.cat && !f.note && !f.day) {
    return error(400, "no_changes", "Nothing to change: send amount, cat, note or day");
  }
  if (!ctx.valid) return failure(R::NoClock);
  const std::string id(idView);
  const auto current = findIn(log, year, month, id, out);
  if (!current) return out;
  if (current->version > kSchemaVersion) return failure(R::NewerSchema);
  if (clientUpdated > 0 && records::api::isStale(clientUpdated, current->updated)) {
    return error(409, "stale", "A newer save already exists", "\"expense\":" + expenseJson(*current));
  }
  ExpenseLog::Edit edit{f.amount, f.cat, f.note, f.day};
  tasks::DayContext stamped = ctx;
  stamped.now = records::api::stampFor(clientUpdated, ctx.now, current->updated);
  const R r = log.edit(stamped, *current, edit);
  if (r != R::Ok) return failure(r);
  if (savedDay) *savedDay = {f.day.value_or(current->day), current->day};
  int ny = year, nm = month;
  if (f.day) {
    int dom = 0;
    tasks::civilOfDay(*f.day, ny, nm, dom);
  }
  const auto saved = findIn(log, ny, nm, id, out);
  if (!saved) return {200, "{\"id\":" + records::quoteString(id) + ",\"saved\":true}"};
  return {200, expenseJson(*saved)};
}

Response remove(ExpenseLog& log, int year, int month, std::string_view idView, int64_t clientUpdated,
                const tasks::DayContext& ctx) {
  Response out;
  if (clientUpdated != 0 && !records::api::clientUpdatedValid(clientUpdated)) {
    return error(400, "bad_u", "u must be an updated time in UTC epoch seconds");
  }
  if (!ctx.valid) return failure(R::NoClock);
  const std::string id(idView);
  const auto current = findIn(log, year, month, id, out);
  if (!current) return out;
  if (current->version > kSchemaVersion) return failure(R::NewerSchema);
  if (clientUpdated > 0 && records::api::isStale(clientUpdated, current->updated)) {
    return error(409, "stale", "A newer save already exists", "\"expense\":" + expenseJson(*current));
  }
  tasks::DayContext stamped = ctx;
  stamped.now = records::api::stampFor(clientUpdated, ctx.now, current->updated);
  const R r = log.remove(stamped, *current);
  if (r != R::Ok) return failure(r);
  return {200, "{\"deleted\":true,\"id\":" + records::quoteString(id) + "}"};
}

}  // namespace expenses::api
