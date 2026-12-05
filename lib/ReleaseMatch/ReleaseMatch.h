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

// True when the tag is well formed and carries a suffix (for example "v0.2.0-rc1").
bool isPreRelease(const char* tag);

// GitHub API URL to read the offered release from: releases/latest (full releases only) when
// includePreReleases is false, else the newest release of the list, pre-releases included.
const char* releaseEndpoint(bool includePreReleases);

}  // namespace release_match
