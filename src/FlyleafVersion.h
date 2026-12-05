#pragma once

// FLYLEAF_VERSION is the user-visible Flyleaf version (About, boot screen, Settings header, web API).
// It comes from [flyleaf] version in platformio.ini; dev builds add -dev-<branch>-<sha> via
// scripts/git_branch.py. CROSSPOINT_VERSION stays the CrossPoint base version for plugin catalogs.
// Boards without a Flyleaf release environment fall back to the CrossPoint version string.
#ifndef FLYLEAF_VERSION
#define FLYLEAF_VERSION CROSSPOINT_VERSION
#endif
