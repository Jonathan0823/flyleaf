#include <gtest/gtest.h>

#include <map>
#include <string>

#include "UiFontSetting.h"

namespace {

// Minimal stand-in for the JSON document: string values keyed by name.
struct FakeDoc {
  std::map<std::string, std::string> values;

  struct Ref {
    FakeDoc& doc;
    std::string key;
    Ref& operator=(const char* v) {
      doc.values[key] = v;
      return *this;
    }
    template <typename T>
    bool is() const {
      return doc.values.count(key) != 0;
    }
    template <typename T>
    T as() const {
      return doc.values.at(key).c_str();
    }
  };
  Ref operator[](const char* key) { return Ref{*this, key}; }
};

}  // namespace

TEST(UiFontSetting, FamilyNameRoundTrips) {
  FakeDoc doc;
  uifont::saveName(doc, "NotoSans");
  char out[32] = "stale";
  uifont::loadName(doc, out, sizeof(out));
  EXPECT_STREQ(out, "NotoSans");
}

TEST(UiFontSetting, BuiltInIsNotWritten) {
  FakeDoc doc;
  uifont::saveName(doc, "");
  EXPECT_TRUE(doc.values.empty());
}

TEST(UiFontSetting, AbsentMeansBuiltIn) {
  FakeDoc doc;
  char out[32] = "stale";
  uifont::loadName(doc, out, sizeof(out));
  EXPECT_STREQ(out, "");
}

TEST(UiFontSetting, LongNameIsTruncatedAndTerminated) {
  FakeDoc doc;
  uifont::saveName(doc, "ABCDEFGHIJKLMNOP");
  char out[8];
  uifont::loadName(doc, out, sizeof(out));
  EXPECT_STREQ(out, "ABCDEFG");
}
