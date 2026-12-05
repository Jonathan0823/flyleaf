#pragma once

#include <cstddef>

// Pure rules for matching a GitHub release to the running firmware. No Arduino, no I/O.
//
// Version text is "[v]MAJOR.MINOR.PATCH[-suffix|+suffix]". The suffix covers pre-release
// ("-rc1") and development ("-dev-<branch>-<sha>") builds. Anything else is malformed.
namespace release_match {

// Writes "flyleaf-<version>-<board>.bin" into out, <version> being the tag without its
// leading 'v'. False (out left empty) when the tag is malformed, the board is empty or the
// name does not fit in cap bytes including the terminator.
bool assetName(const char* tag, const char* board, size_t boardLen, char* out, size_t cap);

// True only when the release tag is strictly newer than the running version.
//   - A malformed tag or running version is never newer.
//   - Major.minor.patch decide first.
//   - With equal numbers, a release tag without a suffix is newer than a running version that
//     has one (an RC or dev build of that release).
//   - With equal numbers, "-rcN" is newer only than a lower "-rcM" running version; never than
//     a plain release or a dev build of the same numbers.
//   - Every other equal case is not newer.
bool isNewer(const char* tag, const char* running);

// True when the tag is well formed and carries a "-" suffix (for example "v0.2.0-rc1").
// A "+meta" suffix is build metadata, not a pre-release.
bool isPreRelease(const char* tag);

// Picks which of two candidate release tags to offer. Either may be null or empty (not found).
// Returns 0 for a, 1 for b, or -1 when neither is newer than the running version. When both are
// newer, the newer of the two wins; a tie goes to a.
int pickNewer(const char* a, const char* b, const char* running);

// GitHub API URL to read the offered release from: releases/latest (full releases only) when
// includePreReleases is false, else the newest release of the list, pre-releases included.
const char* releaseEndpoint(bool includePreReleases);

// Parses an HTTP Date header ("Sun, 06 Nov 1994 08:49:37 GMT") to Unix seconds. False when malformed.
bool parseHttpDate(const char* date, long long& epochOut);

// Minutes until GitHub's API rate limit resets, from a response's status, X-RateLimit-Remaining,
// X-RateLimit-Reset (Unix seconds) and Date headers; null for a missing header. -1 when the response is not
// the rate limit (any other status, or requests remaining). Measured against the server's own Date so the
// device clock does not matter; rounds up, at least 1, and 60 (the limit's window) when the reset is unknown.
int rateLimitWaitMinutes(int status, const char* remaining, const char* reset, const char* date);

// GitHub API URL of the repository itself: answers while the repository is reachable, even with no releases.
const char* repoEndpoint();

}  // namespace release_match
