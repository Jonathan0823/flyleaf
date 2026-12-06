# One record format for all owner data, stored as JSON lines on the SD card

Status: accepted (2026-12-06)

Every kind of owner data (Tasks, Habits, Reading Sessions, Focus Sessions, habit ticks, later expenses) is a Record with the same envelope: a stable ID, its type, a schema version, created and updated times, and a deleted mark. We decided this in Phase 2, before any sync exists, so Phase 3 sync and later migrations deal with one shape instead of one per feature.

Records are JSON, one per line, under `/.flyleaf/` on the SD card (protected from the web file manager). Types the owner edits (Tasks, Habits) live in one file per type that is rewritten through a temporary file and a rename, so a cut write never leaves a half file. Types that record what happened (sessions, ticks) are appended to one file per type per month; a cut-off last line is ignored when reading. Deleting marks the Record deleted instead of removing it, so a later sync can't bring it back.

## Considered options

- One file per type, always rewritten: simple, but rewriting a year of sessions every time a session ends gets slow.
- One file per Record: no rewrites at all, but thousands of small files make FAT directory listing slow.
- A compact binary format: smaller, but not readable or fixable by hand, and the web interface and future apps would need a decoder. Sizes here are small enough not to matter.
