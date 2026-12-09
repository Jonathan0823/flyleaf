#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "ExpenseLog.h"
#include "records/RecordApi.h"

// The JSON API for Expenses (/api/expenses): validation, merge and the JSON shapes. Pure: no firmware headers,
// host-tested in test/expenses. CrossPointWebServer only loads, calls one of these and sends the answer.
//
// Expense JSON: {"id","amount":25000,"cur":"IDR","cat","note","at","day":"YYYY-MM-DD","created","updated",
//                "version","readOnly"}. "readOnly" is true for an Expense written by newer firmware: it is
// returned but can't be edited or deleted (403 newer_schema).
// A month is "YYYY-MM" (?month=, the month of the Expense's Day). The list is {"month","total","expenses":[...]},
// newest Day first. Bodies: create {"amount"(required),"cat"(required),"note"?,"day"?}; update any of
// {"amount","cat","note","day"} plus "u" (the save's updated time, UTC epoch seconds; optional). A "day" in
// another month moves the Expense (same id). A save whose "u" is older than the stored Expense answers
// 409 "stale" with the current Expense and changes nothing. Amount 1-999999999 whole rupiah, cat 1-24 bytes,
// note up to 80 bytes, day today or back 12 months: anything else is 400 (never cut). No clock: 409 no_clock.
namespace expenses::api {

using records::api::Response;

std::string expenseJson(const Expense& e);

// "YYYY-MM" to a year and month. False for anything else.
bool parseMonth(std::string_view text, int& year, int& month);

// {"month","total","expenses":[...]} in pieces (up to a few hundred rows: too big to build as one string).
void listJson(const MonthExpenses& month, const std::function<void(std::string_view)>& sink);

// 201 + the new Expense; 400 bad input; 409 no_clock; 413 / 5xx storage. `random` is 30 bits.
Response create(ExpenseLog& log, std::string_view body, const tasks::DayContext& ctx, uint32_t random);
// 200 + the updated Expense; 400 / 403 newer_schema / 404 / 409 stale or no_clock / 413 / 5xx. `year`/`month` is
// where the Expense is now (before any move).
Response update(ExpenseLog& log, int year, int month, std::string_view id, std::string_view body,
                const tasks::DayContext& ctx);
// 200 {"deleted":true,"id"}; `clientUpdated` is the optional "u" (0 = none).
Response remove(ExpenseLog& log, int year, int month, std::string_view id, int64_t clientUpdated,
                const tasks::DayContext& ctx);

}  // namespace expenses::api
