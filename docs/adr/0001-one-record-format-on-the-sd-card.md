# One record format for all owner data, stored as JSON lines on the SD card

Status: accepted (2026-12-06)

Every kind of owner data (Tasks, Habits, Reading Sessions, Focus Sessions, habit ticks, later expenses) is a Record with the same envelope: a stable ID, its type, a schema version, created and updated times, and a deleted mark. We decided this in Phase 2, before any sync exists, so Phase 3 sync and later migrations deal with one shape instead of one per feature.

Records are JSON, one per line, under `/.flyleaf/` on the SD card (protected from the web file manager). Types the owner edits (Tasks, Habits) live in one file per type that is rewritten through a temporary file and a rename, so a cut write never leaves a half file. Types that record what happened (sessions, ticks) are appended to one file per type per month; a cut-off last line is ignored when reading. Deleting marks the Record deleted instead of removing it, so a later sync can't bring it back.

## Rules the code follows

These were first written in a separate proposed ADR that also numbered itself 0001. It is merged here; each rule was checked against the code.

### Expenses

- An Expense is a Record of type `expense`, schema version 1, with `amount`, `cur` (always `"IDR"`), `cat` (the Category's name when saved), an optional `note`, `at` (UTC epoch seconds) and `day` (the local Day, `"YYYY-MM-DD"`). It also carries `rev`, which goes up by one on every change.
- Amounts are whole rupiah, 1 to 999,999,999. No sen are stored. `cat` is at most 24 bytes and `note` at most 80, cut on a UTF-8 boundary. Renaming or deleting a Category never changes saved Expenses.
- The Day is today or any earlier Day back to the same date a year before. A later Day is refused.
- Expenses live in one file per month of the Expense's Day, `/.flyleaf/expenses/YYYY-MM.jsonl`, appended like other Records of what happened. Showing a month reads only its file. A change appends a line with the same `id` and `rev` + 1, and the newest line wins. Deleting appends a tombstone.
- Moving an Expense to a Day in another month keeps its `id`. The new month gets the line first, then the old month gets a tombstone. A journal file (`move.pending`) written before either lets a later call finish the old month after a failure or a power cut.

### Clock

- A time before 2026-01-01 UTC means the clock was never set (`records::clockIsSane`).
- While the clock is unset, saving an Expense, a Focus Session, a Tick or a Category is refused (`NoClock`), and so is ticking a recurring Task, which needs today's date. Records never carry a made-up or zero time.

### Schema versions

- Adding a field doesn't raise `v`, and readers ignore fields they don't know. Edits keep unknown fields byte for byte.
- A Record with a newer `v` than the firmware writes is never replaced or appended to (`NewerSchema`). Screens and the web show it as read-only. The rule is per Record, not per file. This protects Records after a firmware rollback.

### Line limit

- One Record line is at most 1,024 bytes without the newline. A longer line is refused (`TooLarge`) when saved and skipped when read. Monthly files are capped at 512 KB and editable files at 256 KB.

### Repeat rule and tick undo

- A Task line with a repeat rule (`rep`) is written at `v`:2 as a rollback guard. Firmware that only knows `v`:1 would read it as a plain Task, tick it done for good and drop the rule. Plain Tasks stay at `v`:1.
- Ticking a recurring Task also writes `pt` (the tick time it belongs to), `pd` (the due date before the tick, `""` for none) and `pp` (the pin before it), so the tick can be undone that Day. They count only while `pt` equals `dt`. An untick, or an edit to `due` or `rep`, sets `pt` to 0. These are added fields, so `v` stays 2.

## Considered options

- One file per type, always rewritten: simple, but rewriting a year of sessions every time a session ends gets slow.
- One file per Record: no rewrites at all, but thousands of small files make FAT directory listing slow.
- A compact binary format: smaller, but not readable or fixable by hand, and the web interface and future apps would need a decoder. Sizes here are small enough not to matter.
