# ADR 0001: On-SD record format (D09)

Status: **Proposed** (draft for owner review), 2026-12-06
Roadmap: Phase 2, D09. Phase 3 sync (C07) and CSV export (F06) build on it.

## Context

Phase 2 adds Flyleaf's first user records: items (P02, P03, P04: tasks, recurring tasks and habits as one type with an optional repeat rule), ticks (P04, P10), reading sessions (R06), focus sessions with an intent and outcome (P08) and manual expenses (F02). Later phases sync these records with a phone and a PC (C01, C02, C07) and export them (F06). The roadmap asks for one documented format with stable IDs and a schema version that survives restarts and partial writes, decided before any sync exists.

Constraints:

- **Power cuts and card removal.** The battery can run out and USB Drive mode detaches the card at any moment. A write must never leave a record half-written or a file unreadable.
- **Small, slow storage on FAT.** Writes should be short and rare: one per user action, never one per page turn.
- **Memory.** Internal RAM is about 512 KB. Large buffers go in PSRAM, and every allocation can fail.
- **Owner-owned data.** The vision asks for portable exports and owner-controlled storage, so the files should be readable on a PC without Flyleaf.
- **Small datasets.** One person makes hundreds to a few thousand records a year.
- **Firmware rollback.** OTA and the SD firmware picker can put older firmware on the device. Older firmware must not damage records written by newer firmware.

What the firmware already does:

- Fixed binary records with a version byte, written to a temp file and renamed into place (`FocusService`, `DeviceModeService`, `ProgressFile::writeAtomic`).
- CrossPoint's clipping store (`src/ClippingStore.cpp`) gives each clipping a random 128-bit hex ID (`esp_fill_random`), keeps a sync revision and a pending-upload flag, and records deletions in an append-only `.deleted` journal so sync can see them. Appends roll back by truncating to the old size when a write fails (`ClippingsManager::saveClipping`).
- ArduinoJson is already used for clipping sync.

## Options considered

1. **Binary record files per type**, like `focus.bin`. Compact and fast, but unreadable on a PC, needs a converter for export and a hand-written migration for every layout change.
2. **One JSON file per type, rewritten in full on every change** (temp file + rename). Readable and simple, but every tick rewrites the whole file, and the cost grows over the year.
3. **Append-only JSON Lines per type** (chosen). Every change appends one line; the newest line for an ID wins; the file is compacted now and then.
4. **SQLite on the SD card.** Robust queries, but a large dependency for the flash budget, and FAT plus power cuts make its journal less safe than it looks. Too much for these dataset sizes.

## Decision

### Files

- Records live in the hidden folder `/.flyleaf/records/` on the SD card, apart from CrossPoint's `/.crosspoint/` so custom data stays isolated. The owner can still copy it for backup. There is one file per record type: `items.jsonl` (tasks, recurring tasks and habits), `ticks.jsonl` (an item done on a day), `reading-sessions.jsonl`, `focus-sessions.jsonl` and `expenses.jsonl`.
- Reading and focus sessions get separate files because they have different fields and are read by different screens (reading stats, focus history). A daily review that needs both reads both files.
- Files are UTF-8 JSON Lines: one JSON object per line, each line ending in `\n`.
- The first line is a header: `{"schema":"flyleaf.tasks","v":1}`. `v` is the schema version of that file.

### Records

Every record line has these common fields:

| Field | Meaning |
|---|---|
| `id` | 32 lowercase hex characters, 128 random bits from `esp_fill_random`, as clippings do. Created once, never reused, never derived from content. A record created on a phone or PC keeps the ID its creator gave it, so a repeated sync batch updates instead of duplicating. |
| `rev` | Integer, starts at 1, goes up by one on every change to that record. Phase 3 sync uses it; conflict rules belong to the Phase 3 sync ADR. |
| `upd` | When the record last changed: UTC epoch seconds. |
| `del` | Optional. `true` marks the record as deleted (a tombstone). |

Type-specific fields follow. Rules for them:

- Points in time are UTC epoch seconds. Things that belong to a calendar day (a habit tick, a task's due day) also store the local day as `"YYYY-MM-DD"`, so a later time zone change doesn't move them to another day.
- Money is an integer in the smallest currency unit plus an ISO 4217 code (`"amount":25000,"cur":"IDR"`), never a float.
- Text fields have a fixed byte limit per field, cut on a UTF-8 boundary. A whole line stays under 1 KB.
- Binary data (for example a future voice note, P01) is never stored in a line. It goes in its own file named after the record ID, and the record holds the path.

### Clock

The RTC keeps UTC and normally survives sleep and power-off (FIRMWARE_EVALUATION.md H20). It can still be wrong: after the battery runs completely flat, or on a new device, until it syncs from NTP over Wi-Fi. `HalClock` can't tell a wrong time from a right one today.

- A time is treated as **unset** when it is before 2026-01-01 UTC.
- While the clock is unset, actions that create a record (a tick, a finished session, an expense) **don't save**. The screen says the clock needs setting (connect Wi-Fi once). A session already running is kept in memory and saved once the clock is set, if the device hasn't restarted.
- Never write a record with a made-up or zero time: wrong dates would put ticks on the wrong day and break sync ordering.

### Writes

- **Every change appends one full copy of the record** with `rev` raised by one. Nothing is edited in place.
- An append that fails is rolled back by truncating the file to its old size, as `ClippingsManager::saveClipping` does.
- **When reading a file**, a last line without a final `\n`, or one that isn't valid JSON, is a torn write from a power cut. It is ignored and cut off on the next write. Any other bad line is skipped and logged, not fatal.
- **The newest line for an ID wins.** A record whose newest line has `del: true` is deleted.

### Compaction

- When superseded lines make up more than half of a file, it is rewritten to a temp file holding the header and only the newest line of each ID, then renamed over the original.
- Compaction copies the kept lines **byte for byte**. It never parses a line into a struct and writes it back, so fields added by newer firmware or a companion survive.
- Tombstones are kept through compaction until a later sync ADR says when they can go, because sync needs them to pass on deletions.

### Schema versions

- A reader handles every `v` up to the one it knows. Changes that only add fields don't raise `v`; older readers ignore unknown fields.
- A change that alters the meaning of an existing field raises `v`. The migration runs during the next compaction.
- **A file with a newer `v` than the firmware knows is read-only** for that firmware: it may show the records, but never appends to or compacts the file. This protects records after a firmware rollback.

### Memory

- A store reads its file line by line into a small reusable buffer. It doesn't load the whole file into one block.
- In-memory record tables live in PSRAM. When an allocation fails, the store reports an error and the feature shows it; the reader is never affected.

### Out of scope

These keep their current formats: CrossPoint clippings and highlights (reused as they are, per the reuse-CrossPoint rule), settings, reading progress, and live state such as the running Pomodoro in `focus.bin`. Live state isn't a record: only the finished focus session becomes one.

## Consequences

- The records can be read on a PC with any text editor, and CSV export (F06) is a direct conversion.
- Sync (C07) can send every line whose `rev` the other side hasn't acknowledged. Random IDs and the newest-line-wins rule make a repeated batch harmless.
- Each user action costs one short append. Compaction is the only full rewrite, and it is rare.
- JSON is bigger and slower to parse than binary. That's fine at these sizes, but stores must stream line by line instead of loading whole files.
- Files grow until compaction. The 50 % trigger keeps them under about twice their live size.
- The shared code is small: line append with rollback, torn-line recovery, compaction and the header check. It belongs in one isolated module (for example `src/records/`) used by every store, with host unit tests for torn lines, rollback, compaction and newer-version files.

## Settled with the owner (2026-12-06)

- Records folder is hidden: `/.flyleaf/records/`.
- Reading and focus sessions use separate files. They may overlap in time (a Pomodoro running while reading); each file records its own session.
- Records are not saved while the clock is unset.
- Tasks, recurring tasks and habits are one item type with an optional repeat rule (`items.jsonl`), and completions go in `ticks.jsonl`. An item is ticked at most once per local day, so two sources ticking the same item (P10) don't double count.
- 2026-12-08: a Task line that carries a repeat rule (`rep`) is written at `v`:2 as a rollback guard. This is an
  exception to "adding fields doesn't raise `v`": firmware v0.2.0 would read the line as a plain Task, tick it done for good
  and drop the rule. At `v`:2 it shows the Task but won't edit it. Plain Tasks, and the file as a whole, stay at `v`:1.
- 2026-12-08: ticking a recurring Task also writes `pt` (the tick time it belongs to), `pd` (the due date before the
  tick, `""` for none) and `pp` (the pin before it), so the tick can be undone that Day. They count only while `pt`
  equals `dt`; an untick, or an edit to `due` or `rep`, sets `pt` to 0. Added fields, so `v` stays 2.
