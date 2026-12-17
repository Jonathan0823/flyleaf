#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "ExpenseLog.h"
#include "records/RecordApi.h"

// The JSON API for Expenses (/api/expenses): validation, merge and the JSON shapes. Pure: no firmware headers,
// host-tested in test/expenses. CrossPointWebServer only loads, calls one of these and sends the answer.
//
// Expense JSON:
// {"id","amount","cur":"IDR","fmt":{...},"cat","note","at","day":"YYYY-MM-DD","created","updated","version",
// "readOnly"}. "amount" is in minor units of the Expense's own "cur" (whole rupiah for IDR, cents for USD); "fmt" is
// currencyJson("cur") so the web page can format it. "readOnly" (written by newer firmware) can't be edited or deleted:
// 403 newer_schema. List: ?month=YYYY-MM (the month of the Expense's Day),
// {"month","currency":{...},"total","other","expenses":[...]}, newest Day first. "currency" is currencyJson of the
// selected currency; "total" counts only Expenses saved in it; "other" is how many Expenses of the month are in another
// currency (never added to "total"). Create {"amount","cat","note"?,"day"?,"cur"?}; "cur" must be a code from the
// table, default the selected currency. "cur" cannot be changed by an update (an Expense keeps the currency it was
// saved in); update any of amount/cat/note/day plus "u" (the save's updated time). A "day" in another month moves the
// Expense (same id). A "u" older than the stored Expense: 409 stale with the current Expense, nothing changes. Amount
// 1-999999999 minor units, cat 1-24 bytes, note up to 80, day today or up to 12 months back: anything else is 400,
// never cut. No clock: 409 no_clock.
namespace expenses::api {

using records::api::Response;

std::string expenseJson(const Expense& e);

// "YYYY-MM" to a year and month. False for anything else.
bool parseMonth(std::string_view text, int& year, int& month);

// Receives one piece of the list JSON; `context` is what listJson() was given.
using Sink = void (*)(void* context, std::string_view piece);
// {"month","total","expenses":[...]} in pieces: a month can be too big to build as one string.
// `currency` is the selected one (see "total" and "other" above).
void listJson(const MonthExpenses& month, Sink sink, void* context, std::string_view currency = kDefaultCurrency);

// What a save did to the Expense's Day, set by create() and update() once the save worked, even when the reply is
// only {"id","saved":true} because the read-back failed. The Linked Habit check takes it from here.
struct SavedDay {
  int64_t day = 0;          // the Day the Expense is on now
  int64_t previousDay = 0;  // the Day it was on before (create: the same as `day`)
};

// 201 + the new Expense; 400 bad input; 409 no_clock; 413 / 5xx storage. `random` is 30 bits. `savedDay` (if given)
// is set when the Expense was saved, whatever the reply holds.
// `currency` is the selected currency, used when the body has no "cur"; 400 bad_cur for a "cur" not in the table.
Response create(ExpenseLog& log, std::string_view body, const tasks::DayContext& ctx, uint32_t random,
                SavedDay* savedDay = nullptr, std::string_view currency = kDefaultCurrency);
// 200 + the updated Expense; 400 / 403 newer_schema / 404 / 409 stale or no_clock / 413 / 5xx. `year`/`month` is
// where the Expense is now (before any move). `savedDay` (if given) is set when the edit was saved, whatever the reply
// holds; day equals previousDay unless the edit moved the Expense.
Response update(ExpenseLog& log, int year, int month, std::string_view id, std::string_view body,
                const tasks::DayContext& ctx, SavedDay* savedDay = nullptr);
// 200 {"deleted":true,"id"}; `clientUpdated` is the optional "u" (0 = none).
Response remove(ExpenseLog& log, int year, int month, std::string_view id, int64_t clientUpdated,
                const tasks::DayContext& ctx);

}  // namespace expenses::api
