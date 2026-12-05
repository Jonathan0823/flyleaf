#include <ReleaseMatch.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>

namespace {

std::string nameFor(const char* tag, const char* board) {
  char buf[64];
  if (!release_match::assetName(tag, board, strlen(board), buf, sizeof(buf))) return "";
  return buf;
}

}  // namespace

TEST(ReleaseMatchAssetName, StripsLeadingV) { EXPECT_EQ(nameFor("v0.1.0", "sticky"), "flyleaf-0.1.0-sticky.bin"); }

TEST(ReleaseMatchAssetName, TagWithoutVIsAccepted) {
  EXPECT_EQ(nameFor("0.2.3", "sticky"), "flyleaf-0.2.3-sticky.bin");
}

TEST(ReleaseMatchAssetName, KeepsPreReleaseSuffix) {
  EXPECT_EQ(nameFor("v0.2.0-rc1", "sticky"), "flyleaf-0.2.0-rc1-sticky.bin");
}

TEST(ReleaseMatchAssetName, UsesBoardLengthNotTerminator) {
  char buf[64];
  ASSERT_TRUE(release_match::assetName("v1.0.0", "stickyXYZ", 6, buf, sizeof(buf)));
  EXPECT_STREQ(buf, "flyleaf-1.0.0-sticky.bin");
}

TEST(ReleaseMatchAssetName, MalformedTagGivesNoName) {
  EXPECT_EQ(nameFor("", "sticky"), "");
  EXPECT_EQ(nameFor("v", "sticky"), "");
  EXPECT_EQ(nameFor("latest", "sticky"), "");
  EXPECT_EQ(nameFor("v1.2", "sticky"), "");
  EXPECT_EQ(nameFor("v1.2.x", "sticky"), "");
  EXPECT_EQ(nameFor("vv1.2.3", "sticky"), "");
}

TEST(ReleaseMatchAssetName, EmptyBoardGivesNoName) {
  char buf[64];
  EXPECT_FALSE(release_match::assetName("v1.0.0", "", 0, buf, sizeof(buf)));
  EXPECT_EQ(buf[0], '\0');
}

TEST(ReleaseMatchAssetName, TooSmallBufferGivesNoName) {
  char buf[8];
  EXPECT_FALSE(release_match::assetName("v1.0.0", "sticky", 6, buf, sizeof(buf)));
  EXPECT_EQ(buf[0], '\0');
}

TEST(ReleaseMatchAssetName, ExactFitBufferWorks) {
  const char expected[] = "flyleaf-1.0.0-sticky.bin";
  char buf[sizeof(expected)];
  ASSERT_TRUE(release_match::assetName("v1.0.0", "sticky", 6, buf, sizeof(buf)));
  EXPECT_STREQ(buf, expected);
  char tooSmall[sizeof(expected) - 1];
  EXPECT_FALSE(release_match::assetName("v1.0.0", "sticky", 6, tooSmall, sizeof(tooSmall)));
}

TEST(ReleaseMatchIsNewer, HigherPatchMinorMajorAreNewer) {
  EXPECT_TRUE(release_match::isNewer("v0.1.1", "0.1.0"));
  EXPECT_TRUE(release_match::isNewer("v0.2.0", "0.1.9"));
  EXPECT_TRUE(release_match::isNewer("v1.0.0", "0.9.9"));
}

TEST(ReleaseMatchIsNewer, NumbersCompareNumericallyNotAsText) {
  EXPECT_TRUE(release_match::isNewer("v0.10.0", "0.9.0"));
  EXPECT_FALSE(release_match::isNewer("v0.9.0", "0.10.0"));
}

TEST(ReleaseMatchIsNewer, EqualIsNotNewer) {
  EXPECT_FALSE(release_match::isNewer("v0.1.0", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("0.1.0", "0.1.0"));
}

TEST(ReleaseMatchIsNewer, OlderIsNotNewer) {
  EXPECT_FALSE(release_match::isNewer("v0.1.0", "0.1.1"));
  EXPECT_FALSE(release_match::isNewer("v0.1.9", "0.2.0"));
  EXPECT_FALSE(release_match::isNewer("v1.9.9", "2.0.0"));
}

TEST(ReleaseMatchIsNewer, LeadingVOnEitherSideIsIgnored) {
  EXPECT_TRUE(release_match::isNewer("v0.2.0", "v0.1.0"));
  EXPECT_FALSE(release_match::isNewer("0.1.0", "v0.1.0"));
}

TEST(ReleaseMatchIsNewer, MalformedTagIsNotNewer) {
  EXPECT_FALSE(release_match::isNewer("", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("v", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("nightly", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("v1.2", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("v1.2.3.4", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("v9.x.0", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("v9.9.9-", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer(nullptr, "0.1.0"));
}

TEST(ReleaseMatchIsNewer, MalformedRunningVersionIsNotNewer) {
  EXPECT_FALSE(release_match::isNewer("v9.9.9", ""));
  EXPECT_FALSE(release_match::isNewer("v9.9.9", "unknown"));
  EXPECT_FALSE(release_match::isNewer("v9.9.9", "1.2"));
  EXPECT_FALSE(release_match::isNewer("v9.9.9", nullptr));
}

TEST(ReleaseMatchIsNewer, OverlongNumberIsMalformed) {
  EXPECT_FALSE(release_match::isNewer("v99999999999.0.0", "0.1.0"));
}

TEST(ReleaseMatchIsNewer, ReleaseOfSameNumbersBeatsRcBuild) {
  EXPECT_TRUE(release_match::isNewer("v0.2.0", "0.2.0-rc1"));
}

TEST(ReleaseMatchIsNewer, ReleaseOfSameNumbersBeatsDevBuild) {
  EXPECT_TRUE(release_match::isNewer("v0.1.0", "0.1.0-dev-feat-abc1234"));
}

TEST(ReleaseMatchIsNewer, PreReleaseTagIsNotNewerThanSameNumbers) {
  EXPECT_FALSE(release_match::isNewer("v0.2.0-rc1", "0.2.0"));
  EXPECT_FALSE(release_match::isNewer("v0.2.0-rc1", "0.2.0-dev-main-abc1234"));
}

TEST(ReleaseMatchIsNewer, HigherNumbersBeatRcAndDevBuilds) {
  EXPECT_TRUE(release_match::isNewer("v0.3.0", "0.2.0-rc1"));
  EXPECT_TRUE(release_match::isNewer("v0.2.1", "0.2.0-dev-main-abc1234"));
}

TEST(ReleaseMatchIsNewer, LowerNumbersNeverBeatRcOrDevBuilds) {
  EXPECT_FALSE(release_match::isNewer("v0.1.0", "0.2.0-rc1"));
  EXPECT_FALSE(release_match::isNewer("v0.1.0", "2.0.0-dev-main-abc1234"));
}

TEST(ReleaseMatchIsNewer, InstalledReleaseDoesNotLoop) { EXPECT_FALSE(release_match::isNewer("v0.1.0", "0.1.0")); }

TEST(ReleaseMatchIsNewer, RcSuffixComparesNumerically) {
  EXPECT_TRUE(release_match::isNewer("v0.2.0-rc2", "0.2.0-rc1"));
  EXPECT_TRUE(release_match::isNewer("v0.2.0-rc10", "0.2.0-rc9"));
  EXPECT_FALSE(release_match::isNewer("v0.2.0-rc1", "0.2.0-rc2"));
  EXPECT_FALSE(release_match::isNewer("v0.2.0-rc1", "0.2.0-rc1"));
}

TEST(ReleaseMatchIsNewer, RcIsNeverNewerThanItsPlainRelease) {
  EXPECT_FALSE(release_match::isNewer("v0.2.0-rc1", "0.2.0"));
  EXPECT_FALSE(release_match::isNewer("v0.2.0-rc9", "0.2.0"));
  EXPECT_TRUE(release_match::isNewer("v0.2.0", "0.2.0-rc9"));
}

TEST(ReleaseMatchIsNewer, DevBuildIsNotOfferedRcOfSameVersion) {
  EXPECT_FALSE(release_match::isNewer("v0.2.0-rc1", "0.2.0-dev-main-abc1234"));
}

TEST(ReleaseMatchIsNewer, RcOfNewerVersionIsOfferedToOlderRelease) {
  EXPECT_TRUE(release_match::isNewer("v0.2.0-rc1", "0.1.0"));
  EXPECT_FALSE(release_match::isNewer("v0.1.0-rc1", "0.1.0"));
  EXPECT_TRUE(release_match::isNewer("v0.2.0-rc1", "0.1.0-dev-main-abc1234"));
}

TEST(ReleaseMatchIsPreRelease, SuffixMarksPreRelease) {
  EXPECT_TRUE(release_match::isPreRelease("v0.2.0-rc1"));
  EXPECT_FALSE(release_match::isPreRelease("v0.2.0"));
  EXPECT_FALSE(release_match::isPreRelease("v0.2.0+build5"));
  EXPECT_TRUE(release_match::isPreRelease("v0.2.0-dev-main-abc1234"));
  EXPECT_FALSE(release_match::isPreRelease("garbage"));
  EXPECT_FALSE(release_match::isPreRelease(nullptr));
}

TEST(ReleaseMatchPickNewer, NewerStableBeatsOlderListItem) {
  EXPECT_EQ(release_match::pickNewer("v0.3.0", "v0.3.0-rc1", "0.2.0"), 0);
}

TEST(ReleaseMatchPickNewer, NewerRcBeatsOlderStable) {
  EXPECT_EQ(release_match::pickNewer("v0.2.0", "v0.3.0-rc1", "0.1.0"), 1);
}

TEST(ReleaseMatchPickNewer, TieGoesToFirst) {
  EXPECT_EQ(release_match::pickNewer("v0.2.0", "v0.2.0", "0.1.0"), 0);
}

TEST(ReleaseMatchPickNewer, OnlyTheNewerThanRunningCandidateIsPicked) {
  EXPECT_EQ(release_match::pickNewer("v0.1.0", "v0.3.0", "0.2.0"), 1);
  EXPECT_EQ(release_match::pickNewer("v0.3.0", "v0.1.0", "0.2.0"), 0);
}

TEST(ReleaseMatchPickNewer, NoneNewerOrMissingGivesMinusOne) {
  EXPECT_EQ(release_match::pickNewer("v0.1.0", "v0.2.0", "0.2.0"), -1);
  EXPECT_EQ(release_match::pickNewer(nullptr, nullptr, "0.2.0"), -1);
  EXPECT_EQ(release_match::pickNewer("", "garbage", "0.2.0"), -1);
}

TEST(ReleaseMatchPickNewer, MissingCandidateFallsToTheOther) {
  EXPECT_EQ(release_match::pickNewer(nullptr, "v0.3.0", "0.2.0"), 1);
  EXPECT_EQ(release_match::pickNewer("v0.3.0", nullptr, "0.2.0"), 0);
}

TEST(ReleaseMatchEndpoint, OffUsesLatestEndpoint) {
  EXPECT_STREQ(release_match::releaseEndpoint(false),
               "https://api.github.com/repos/Jonathan0823/flyleaf/releases/latest");
}

TEST(ReleaseMatchEndpoint, OnUsesReleaseList) {
  EXPECT_STREQ(release_match::releaseEndpoint(true),
               "https://api.github.com/repos/Jonathan0823/flyleaf/releases?per_page=1");
}
