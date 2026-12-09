#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "CategoryList.h"
#include "records/RecordApi.h"

// The JSON API for the Expense Categories (/api/expense-categories): validation and the JSON shapes. Pure: no
// firmware headers, host-tested in test/expenses. CrossPointWebServer only loads the list, calls one of these and
// sends the answer.
//
// List JSON: {"max":12,"categories":[{"id","name","locked"},...]}, in picker order, Other last. "locked" is true for
// Other (no rename, no delete). Every answer that succeeds carries the whole list. Bodies: add {"name"}; rename
// {"name"}; reorder {"ids":[...]} with every id except Other's, once each, in the new order (one save).
// Errors: 400 bad_name / duplicate_name / bad_order / bad_json, 403 other_locked / newer_schema, 404 not_found,
// 409 cat_cap (12 incl. Other) / no_clock, 413, 503 out_of_memory, 500 io_error. A rename or delete never changes
// saved Expenses.
namespace expenses::api {

using records::api::Response;

std::string categoriesJson(const CategoryList& list);

// 200 + the list.
Response listCategories(const CategoryList& list);
// 201 + the list. `random` is 30 bits.
Response addCategory(CategoryList& list, std::string_view body, int64_t now, uint32_t random);
// 200 + the list.
Response renameCategory(CategoryList& list, std::string_view id, std::string_view body, int64_t now);
Response deleteCategory(CategoryList& list, std::string_view id, int64_t now);
Response reorderCategories(CategoryList& list, std::string_view body, int64_t now);

}  // namespace expenses::api
