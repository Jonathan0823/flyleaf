#include "CategoryApi.h"

#include <string>
#include <vector>

namespace expenses::api {

using records::api::error;
using records::api::Get;

namespace {

using R = CategoryList::Result;

Response failure(R r) {
  switch (r) {
    case R::BadName:
      return error(400, "bad_name", "name must be 1 to 24 bytes without control characters");
    case R::Duplicate:
      return error(400, "duplicate_name", "Another Category already has that name");
    case R::Cap:
      return error(409, "cat_cap", "At most " + std::to_string(kMaxCategories) + " Categories, Other included");
    case R::NotFound:
      return error(404, "not_found", "No such Category");
    case R::OtherLocked:
      return error(403, "other_locked", "Other can't be renamed or deleted");
    case R::BadOrder:
      return error(400, "bad_order", "ids must list every Category except Other, once each");
    case R::NoClock:
      return records::api::noClockError();
    case R::NewerSchema:
      return error(403, "newer_schema", "Written by newer firmware: read-only");
    case R::TooLarge:
      return error(413, "too_large", "The Categories file is too large");
    case R::OutOfMemory:
      return error(503, "out_of_memory", "Out of memory; try again");
    case R::Ok:
    case R::IoError:
      break;
  }
  return error(500, "io_error", "Could not read or write the Categories file");
}

bool readName(std::string_view body, std::string& name, Response& out) {
  if (!records::api::checkBody(body, out)) return false;
  if (records::api::getString(body, "name", name) != Get::Ok) {
    out = error(400, "bad_name", "name is required and must be text");
    return false;
  }
  return true;
}

// {"ids":["A","B"]}: ids are plain base32, so no escapes are read.
bool readIds(std::string_view body, std::vector<std::string>& ids, Response& out) {
  if (!records::api::checkBody(body, out)) return false;
  std::string_view raw;
  if (!records::fieldRaw(body, "ids", raw)) {
    out = error(400, "bad_order", "ids must be a list of Category ids");
    return false;
  }
  const auto bad = [&out] {
    out = error(400, "bad_order", "ids must be a list of Category ids");
    return false;
  };
  const auto skip = [&raw] {
    while (!raw.empty() && (raw.front() == ' ' || raw.front() == '\t' || raw.front() == '\n' || raw.front() == '\r')) {
      raw.remove_prefix(1);
    }
  };
  skip();
  if (raw.empty() || raw.front() != '[') return bad();
  raw.remove_prefix(1);
  skip();
  if (!raw.empty() && raw.front() == ']') return true;
  while (true) {
    skip();
    if (raw.empty() || raw.front() != '"') return bad();
    raw.remove_prefix(1);
    const size_t end = raw.find('"');
    if (end == std::string_view::npos) return bad();
    const std::string_view id = raw.substr(0, end);
    if (id.find('\\') != std::string_view::npos || ids.size() >= kMaxCategories) return bad();
    ids.emplace_back(id);
    raw.remove_prefix(end + 1);
    skip();
    if (raw.empty()) return bad();
    if (raw.front() == ']') return true;
    if (raw.front() != ',') return bad();
    raw.remove_prefix(1);
  }
}

}  // namespace

std::string categoriesJson(const CategoryList& list) {
  std::string out = "{\"max\":" + std::to_string(kMaxCategories) + ",\"categories\":[";
  const auto& names = list.names();
  const auto& ids = list.ids();
  for (size_t i = 0; i < names.size(); ++i) {
    if (i != 0) out += ',';
    const std::string_view name(names[i].data(), names[i].size());
    records::LineWriter w;
    w.str("id", std::string_view(ids[i].data(), ids[i].size()))
        .str("name", name)
        .boolean("locked", name == kOtherCategory);
    out += w.finish();
  }
  out += "]}";
  return out;
}

Response listCategories(const CategoryList& list) { return {200, categoriesJson(list)}; }

Response addCategory(CategoryList& list, std::string_view body, int64_t now, uint32_t random) {
  Response out;
  std::string name;
  if (!readName(body, name, out)) return out;
  const R r = list.add(now, random, name);
  if (r != R::Ok) return failure(r);
  return {201, categoriesJson(list)};
}

Response renameCategory(CategoryList& list, std::string_view id, std::string_view body, int64_t now) {
  Response out;
  std::string name;
  if (!readName(body, name, out)) return out;
  const R r = list.rename(now, id, name);
  if (r != R::Ok) return failure(r);
  return {200, categoriesJson(list)};
}

Response deleteCategory(CategoryList& list, std::string_view id, int64_t now) {
  const R r = list.remove(now, id);
  if (r != R::Ok) return failure(r);
  return {200, categoriesJson(list)};
}

Response reorderCategories(CategoryList& list, std::string_view body, int64_t now) {
  Response out;
  std::vector<std::string> ids;
  if (!readIds(body, ids, out)) return out;
  const R r = list.reorder(now, ids);
  if (r != R::Ok) return failure(r);
  return {200, categoriesJson(list)};
}

}  // namespace expenses::api
