#include <gtest/gtest.h>

#include "FakeRecordIo.h"
#include "TaskApi.h"
#include "records/RecordId.h"

using namespace tasks;
namespace api = tasks::api;

namespace {
constexpr int64_t kNow = 1'790'000'000;
const char* kPath = "/.flyleaf/tasks.jsonl";

struct Fixture {
  FakeRecordIo io;
  TaskList list{io};
  Fixture() { list.load(); }
  std::string created(const std::string& body, uint32_t random = 1) {
    const auto r = api::create(list, body, kNow, random);
    EXPECT_EQ(r.status, 201) << r.body;
    std::string id;
    records::fieldString(r.body, "id", id);
    return id;
  }
};

bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
}  // namespace

TEST(TaskApi, CreateReturnsTheTaskWithItsStableId) {
  Fixture f;
  const auto r = api::create(f.list, R"({"title":"  Buy milk ","due":"2026-12-24","pinned":true})", kNow, 7);
  EXPECT_EQ(r.status, 201);
  std::string id, title, due;
  ASSERT_TRUE(records::fieldString(r.body, "id", id));
  EXPECT_TRUE(records::isValidId(id));
  EXPECT_TRUE(records::fieldString(r.body, "title", title));
  EXPECT_EQ(title, "Buy milk");
  EXPECT_TRUE(records::fieldString(r.body, "due", due));
  EXPECT_EQ(due, "2026-12-24");
  bool pinned = false, readOnly = true;
  EXPECT_TRUE(records::fieldBool(r.body, "pinned", pinned));
  EXPECT_TRUE(pinned);
  EXPECT_TRUE(records::fieldBool(r.body, "readOnly", readOnly));
  EXPECT_FALSE(readOnly);
  ASSERT_NE(f.list.find(id), nullptr);
}

TEST(TaskApi, CreateWithoutDueGivesNullDue) {
  Fixture f;
  const auto r = api::create(f.list, R"({"title":"x"})", kNow, 1);
  EXPECT_EQ(r.status, 201);
  EXPECT_TRUE(has(r.body, "\"due\":null"));
}

TEST(TaskApi, BadInputGets4xxAndLeavesTheFileAlone) {
  Fixture f;
  f.created(R"({"title":"keep"})");
  const std::string before = f.io.files[kPath];
  const char* bad[] = {
      "not json",
      R"({"title":"x")",                      // torn
      R"([1,2])",                             // not an object
      R"({})",                                // no title
      R"({"title":5})",                       // wrong type
      R"({"title":"   "})",                   // empty after trim
      R"({"title":"x","due":"2026-02-30"})",  // impossible date
      R"({"title":"x","due":20261224})",      // wrong type
      R"({"title":"x","pinned":"yes"})",      // wrong type
  };
  for (const char* body : bad) {
    const auto r = api::create(f.list, body, kNow, 2);
    EXPECT_GE(r.status, 400) << body;
    EXPECT_LT(r.status, 500) << body;
    EXPECT_TRUE(has(r.body, "\"error\"")) << body;
  }
  EXPECT_EQ(f.io.files[kPath], before);
  EXPECT_EQ(api::create(f.list, std::string(5000, ' ') + "{}", kNow, 3).status, 413);
}

TEST(TaskApi, OverlongTitleOfEscapesIsTooLargeNotCorrupt) {
  Fixture f;
  const auto r = api::create(f.list, "{\"title\":\"" + std::string(190, '\x01') + "\"}", kNow, 1);
  // 190 control characters escape to ~1100 bytes: over the line limit.
  EXPECT_EQ(r.status, 413);
  EXPECT_TRUE(f.io.files[kPath].empty());
}

TEST(TaskApi, UpdateChangesOnlyTheSentFieldsAndKeepsUnknownMembers) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a","due":"2026-12-24"})");
  // A member this firmware doesn't know, added by hand.
  auto& file = f.io.files[kPath];
  file.insert(file.find("\"title\""), "\"future\":[1,2],");
  ASSERT_TRUE(f.list.load());
  const auto r = api::update(f.list, id, R"({"title":"b","pinned":true,"due":null})", kNow + 5);
  EXPECT_EQ(r.status, 200) << r.body;
  const Task* t = f.list.find(id);
  ASSERT_NE(t, nullptr);
  EXPECT_EQ(std::string(t->title), "b");
  EXPECT_TRUE(t->pinned);
  EXPECT_FALSE(t->hasDue);
  EXPECT_EQ(t->updated, kNow + 5);
  EXPECT_TRUE(has(f.io.files[kPath], "\"future\":[1,2]"));
}

TEST(TaskApi, TickAndUntick) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  EXPECT_EQ(api::update(f.list, id, R"({"done":true})", kNow + 1).status, 200);
  EXPECT_TRUE(f.list.find(id)->done);
  EXPECT_EQ(f.list.find(id)->doneAt, kNow + 1);
  EXPECT_EQ(api::update(f.list, id, R"({"done":false})", kNow + 2).status, 200);
  EXPECT_FALSE(f.list.find(id)->done);
}

TEST(TaskApi, UpdateRejectsBadInput) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  const std::string before = f.io.files[kPath];
  const char* bad[] = {"{}",
                       R"({"title":""})",
                       R"({"title":1})",
                       R"({"due":"tomorrow"})",
                       R"({"done":"true"})",
                       R"({"pinned":1})",
                       R"({"title":"b","u":"now"})",
                       R"({"title":"b","u":-4})",
                       R"({"title":"b","u":99999999999999})",
                       "garbage"};
  for (const char* body : bad) {
    const auto r = api::update(f.list, id, body, kNow + 1);
    EXPECT_EQ(r.status, 400) << body;
  }
  EXPECT_EQ(f.io.files[kPath], before);
}

TEST(TaskApi, UnknownIdIs404) {
  Fixture f;
  EXPECT_EQ(api::update(f.list, "NOSUCHID00000000", R"({"title":"b"})", kNow).status, 404);
  EXPECT_EQ(api::remove(f.list, "NOSUCHID00000000", 0, kNow).status, 404);
}

TEST(TaskApi, LastWriteWinsByUpdatedTime) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  EXPECT_EQ(api::update(f.list, id, R"({"title":"newer","u":1790000100})", kNow).status, 200);
  // An older save loses and is told what is stored.
  const auto stale = api::update(f.list, id, R"({"title":"older","u":1790000050})", kNow);
  EXPECT_EQ(stale.status, 409);
  EXPECT_TRUE(has(stale.body, "\"stale\""));
  EXPECT_TRUE(has(stale.body, "\"title\":\"newer\""));
  EXPECT_EQ(std::string(f.list.find(id)->title), "newer");
  // Same time: the later arrival wins. A later time wins.
  EXPECT_EQ(api::update(f.list, id, R"({"title":"same","u":1790000100})", kNow).status, 200);
  EXPECT_EQ(api::update(f.list, id, R"({"title":"later","u":1790000200})", kNow).status, 200);
  EXPECT_EQ(std::string(f.list.find(id)->title), "later");
  EXPECT_EQ(f.list.find(id)->updated, 1790000200);
  // Delete follows the same rule.
  EXPECT_EQ(api::remove(f.list, id, 1790000150, kNow).status, 409);
  EXPECT_NE(f.list.find(id), nullptr);
  EXPECT_EQ(api::remove(f.list, id, 1790000300, kNow).status, 200);
  EXPECT_EQ(f.list.find(id), nullptr);
}

TEST(TaskApi, WithoutAClientTimeTheDeviceClockIsUsedAndNeverGoesBack) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  EXPECT_EQ(api::update(f.list, id, R"({"title":"b"})", 0).status, 200);  // clock unset
  EXPECT_GE(f.list.find(id)->updated, kNow);
}

TEST(TaskApi, DeleteTombstonesAndTheListNoLongerShowsIt) {
  Fixture f;
  const std::string a = f.created(R"({"title":"a"})", 1);
  f.created(R"({"title":"b"})", 2);
  const auto r = api::remove(f.list, a, 0, kNow + 3);
  EXPECT_EQ(r.status, 200);
  EXPECT_TRUE(has(r.body, "\"deleted\":true"));
  std::string out;
  api::listJson(f.list, [&](std::string_view p) { out += p; });
  EXPECT_FALSE(has(out, "\"title\":\"a\""));
  EXPECT_TRUE(has(out, "\"title\":\"b\""));
  EXPECT_TRUE(has(f.io.files[kPath], "\"del\""));
  EXPECT_EQ(api::remove(f.list, a, 0, kNow + 4).status, 404);
}

TEST(TaskApi, NewerSchemaRecordsAreReturnedButNotEditable) {
  Fixture f;
  const std::string id = f.created(R"({"title":"mine"})");
  f.io.files[kPath] +=
      R"({"id":"01KB2M9Q3X7A4F2H","t":"task","v":3,"c":1790000000,"u":1790000000,"title":"from the future"})"
      "\n";
  ASSERT_TRUE(f.list.load());
  std::string out;
  api::listJson(f.list, [&](std::string_view p) { out += p; });
  EXPECT_TRUE(has(out, "from the future"));
  EXPECT_TRUE(has(out, "\"readOnly\":true"));
  const std::string before = f.io.files[kPath];
  EXPECT_EQ(api::update(f.list, "01KB2M9Q3X7A4F2H", R"({"title":"x"})", kNow).status, 403);
  EXPECT_EQ(api::remove(f.list, "01KB2M9Q3X7A4F2H", 0, kNow).status, 403);
  EXPECT_EQ(f.io.files[kPath], before);
  EXPECT_EQ(api::update(f.list, id, R"({"title":"still fine"})", kNow).status, 200);
}

TEST(TaskApi, ListIsValidJsonForEmptyAndFilled) {
  Fixture f;
  std::string out;
  api::listJson(f.list, [&](std::string_view p) { out += p; });
  EXPECT_EQ(out, "{\"tasks\":[]}");
  f.created(R"({"title":"a \"quoted\" name"})", 1);
  f.created(R"({"title":"b"})", 2);
  out.clear();
  api::listJson(f.list, [&](std::string_view p) { out += p; });
  EXPECT_TRUE(records::isCompleteObject(out));
  EXPECT_TRUE(has(out, "a \\\"quoted\\\" name"));
}

TEST(TaskApi, OpenCapGives409) {
  Fixture f;
  for (size_t i = 0; i < kMaxOpenTasks; i++) {
    ASSERT_EQ(f.list.add("t", false, 0, false, kNow, static_cast<uint32_t>(i + 1)), TaskList::Result::Ok);
  }
  const auto r = api::create(f.list, R"({"title":"one more"})", kNow, 99999);
  EXPECT_EQ(r.status, 409);
  EXPECT_TRUE(has(r.body, "cap_reached"));
}

TEST(TaskApi, UnreadableFileIs500) {
  FakeRecordIo io;
  io.failReads = true;
  TaskList list(io);
  list.load();
  EXPECT_EQ(api::create(list, R"({"title":"x"})", kNow, 1).status, 500);
  EXPECT_EQ(api::remove(list, "X", 0, kNow).status, 500);
}

namespace {
tasks::DayContext ctxAt(int64_t day) { return makeDayContext(day * 86400 + 3600, 0); }
}  // namespace

TEST(TaskApiRepeat, CreateWithRuleReturnsRepAndFirstDue) {
  Fixture f;
  const auto ctx = ctxAt(20600);
  const auto r = api::create(f.list, R"({"title":"a","rep":{"every":3}})", kNow, 1, ctx);
  ASSERT_EQ(r.status, 201) << r.body;
  EXPECT_TRUE(has(r.body, "\"rep\":{\"every\":3}")) << r.body;
  EXPECT_TRUE(has(r.body, "\"due\":\"" + formatDay(20600) + "\"")) << r.body;
}

TEST(TaskApiRepeat, PlainTaskHasNullRep) {
  Fixture f;
  const auto r = api::create(f.list, R"({"title":"a"})", kNow, 1);
  EXPECT_TRUE(has(r.body, "\"rep\":null")) << r.body;
}

TEST(TaskApiRepeat, RuleWithoutDueAndWithoutClockIsRefused) {
  Fixture f;
  const auto r = api::create(f.list, R"({"title":"a","rep":{"wd":[0,3]}})", kNow, 1);
  EXPECT_EQ(r.status, 409) << r.body;
  EXPECT_TRUE(has(r.body, "no_clock"));
  EXPECT_EQ(f.list.tasks().size(), 0u);
}

TEST(TaskApiRepeat, MalformedRepIs400AndChangesNothing) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  const std::string before = f.io.files[kPath];
  const char* bad[] = {R"({"rep":5})",           R"({"rep":"every"})",           R"({"rep":{}})",
                       R"({"rep":{"every":0}})", R"({"rep":{"every":400}})",     R"({"rep":{"wd":[7]}})",
                       R"({"rep":{"md":32}})",   R"({"rep":{"every":1,"md":3}})"};
  for (const char* body : bad) {
    EXPECT_EQ(api::update(f.list, id, body, kNow + 1, ctxAt(20600)).status, 400) << body;
    EXPECT_EQ(
        api::create(f.list, std::string(R"({"title":"x","due":"2026-01-01","rep":)") + (body + 7), kNow, 2).status,
        400);
  }
  EXPECT_EQ(f.io.files[kPath], before);
}

TEST(TaskApiRepeat, UpdateSetsAndNullClearsTheRule) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a","due":"2026-03-01"})");
  auto r = api::update(f.list, id, R"({"rep":{"md":31}})", kNow + 1, ctxAt(20600));
  ASSERT_EQ(r.status, 200) << r.body;
  EXPECT_TRUE(has(r.body, "\"rep\":{\"md\":31}"));
  r = api::update(f.list, id, R"({"rep":null})", kNow + 2, ctxAt(20600));
  ASSERT_EQ(r.status, 200) << r.body;
  EXPECT_TRUE(has(r.body, "\"rep\":null"));
}

TEST(TaskApiRepeat, DoneTrueOnARecurringTaskRollsForward) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a","due":"2026-03-01","rep":{"every":2}})");
  int64_t due = 0;
  ASSERT_TRUE(parseDay("2026-03-01", due));
  const auto r = api::update(f.list, id, R"({"done":true})", kNow + 1, ctxAt(due));
  ASSERT_EQ(r.status, 200) << r.body;
  EXPECT_TRUE(has(r.body, "\"done\":false")) << r.body;
  EXPECT_TRUE(has(r.body, "\"due\":\"" + formatDay(due + 2) + "\"")) << r.body;
}

TEST(TaskApiRepeat, DoneTrueOnARecurringTaskWithoutClockIs409) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a","due":"2026-03-01","rep":{"every":2}})");
  const auto r = api::update(f.list, id, R"({"done":true})", kNow + 1);
  EXPECT_EQ(r.status, 409) << r.body;
  EXPECT_TRUE(has(r.body, "no_clock"));
}

TEST(TaskApiRepeat, NullRepOnATaskWithoutARuleIsNoChange) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a"})");
  const std::string before = f.io.files[kPath];
  const auto r = api::update(f.list, id, R"({"rep":null})", kNow + 1, ctxAt(20600));
  EXPECT_EQ(r.status, 400) << r.body;
  EXPECT_TRUE(has(r.body, "no_changes"));
  EXPECT_EQ(f.io.files[kPath], before);
}

TEST(TaskApiRepeat, RepAcceptsAnyJsonWhitespace) {
  Fixture f;
  const auto r = api::create(f.list, "{\"title\":\"a\",\"rep\":\r\n{ \"wd\" : [ 0,\t3 ]\n}\r}", kNow, 1, ctxAt(20600));
  ASSERT_EQ(r.status, 201) << r.body;
  EXPECT_TRUE(has(r.body, "\"rep\":{\"wd\":[0,3]}")) << r.body;
}

TEST(TaskApiRepeat, TickingPastTheLastStorableDayIs409) {
  Fixture f;
  const std::string id = f.created(R"({"title":"a","due":"9999-12-31","rep":{"every":1}})");
  const std::string before = f.io.files[kPath];
  const auto r = api::update(f.list, id, R"({"done":true})", kNow + 1, ctxAt(20600));
  EXPECT_EQ(r.status, 409) << r.body;
  EXPECT_TRUE(has(r.body, "due_out_of_range")) << r.body;
  EXPECT_EQ(f.io.files[kPath], before);
}

TEST(TaskApi, TickUndoableIsTrueOnlyWhileARecurringTicksStateStands) {
  Fixture f;
  const DayContext ctx = makeDayContext(kNow, 0);
  const std::string today = formatDay(ctx.today);
  const auto made = api::create(f.list, R"({"title":"water","rep":{"every":1},"due":")" + today + "\"}", kNow, 1, ctx);
  ASSERT_EQ(made.status, 201) << made.body;
  EXPECT_TRUE(has(made.body, "\"tickUndoable\":false"));
  std::string id;
  ASSERT_TRUE(records::fieldString(made.body, "id", id));

  const auto ticked = api::update(f.list, id, R"({"done":true})", kNow + 1, ctx);
  ASSERT_EQ(ticked.status, 200) << ticked.body;
  EXPECT_TRUE(has(ticked.body, "\"tickUndoable\":true"));

  // Moving the due date back drops the undo state; doneAt stays, but the tick no longer stands.
  const auto moved = api::update(f.list, id, R"({"due":")" + today + "\"}", kNow + 2, ctx);
  ASSERT_EQ(moved.status, 200) << moved.body;
  EXPECT_TRUE(has(moved.body, "\"tickUndoable\":false"));
}
