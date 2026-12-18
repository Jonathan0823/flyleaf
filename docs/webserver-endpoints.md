# Webserver Endpoints

This document describes the HTTP, WebSocket, WebDAV, and discovery endpoints
available while Flyleaf is in File Transfer or Calibre Wireless mode.

- HTTP server: port 80
- WebSocket upload server: port 81
- UDP discovery listener: port 8134
- WebDAV: port 80, handled by the same HTTP server

Examples use `flyleaf.local`. If mDNS does not resolve on your network, use
the IP address shown on the device screen.

## HTTP Pages

| Method | Path | Purpose |
|--------|------|---------|
| `GET` | `/` | Home/status page |
| `GET` | `/files` | File manager page |
| `GET` | `/settings` | Web settings page |
| `GET` | `/fonts` | SD-card font manager page |
| `GET` | `/tasks` | Tasks page (list, add, edit, tick, repeat rules) |
| `GET` | `/expenses` | Expenses page (one month at a time: totals, add, edit, delete; edit the Categories) |
| `GET` | `/plugins` | Plugins page (web settings of SD-card plugins) |
| `GET` | `/js/jszip.min.js` | JavaScript asset used by the file manager |
| `GET` | `/js/epub-optimizer.js` | File manager EPUB optimizer, loaded with JSZip only when needed |
| `GET` | `/js/plugin-host.js` | Browser plugin host shared by the Plugins, File Manager, and `/plugins-run` pages |

HTML page responses, including `304 Not Modified`, set the cookie `cpPlugins=1` while
plugins are enabled and `cpPlugins=0` otherwise. The page header uses it to hide the
Plugins link.

## Device Status

### `GET /api/status`

```bash
curl http://flyleaf.local/api/status
```

Response:

```json
{
  "version": "1.0.0",
  "firmwareFamily": "crosspoint",
  "pluginApi": 1,
  "pluginCapabilities": "catalog.lists,catalog.notices,catalog.bundle_install,catalog.version_tracking,catalog.compatibility,catalog.item_details,catalog.encoded_item_fields,catalog.list_index_mapping",
  "ip": "192.168.1.100",
  "mode": "STA",
  "rssi": -45,
  "freeHeap": 123456,
  "uptime": 3600,
  "device": "X4"
}
```

| Field | Type | Description |
|-------|------|-------------|
| `version` | string | Firmware version |
| `firmwareFamily` | string | Stable compatibility family; stock CrossPoint uses `crosspoint` |
| `pluginApi` | number | Numeric plugin API level used for catalog compatibility |
| `pluginCapabilities` | string | Comma-separated firmware capabilities used for catalog compatibility |
| `ip` | string | Device IP address |
| `mode` | string | `"STA"` for joined Wi-Fi or `"AP"` for hotspot mode |
| `rssi` | number | Wi-Fi RSSI in dBm; `0` in AP mode |
| `freeHeap` | number | Free heap in bytes |
| `uptime` | number | Seconds since boot |
| `deviceId` | string | With `?plugin=<name>`: 64 hex chars, stable per device and plugin (SHA-256 of an on-device NVS secret and the name); omitted if NVS is unavailable |
| `device` | string | `"X3"` or `"X4"` hardware detection |

## File Management

### `GET /api/files`

Lists files and folders under a directory.

```bash
curl "http://flyleaf.local/api/files?path=/Books"
```

Query parameters:

| Parameter | Required | Default | Description |
|-----------|----------|---------|-------------|
| `path` | No | `/` | Directory to list |

Response:

```json
[
  {"name":"MyBook.epub","size":1234567,"isDirectory":false,"isEpub":true},
  {"name":"Notes","size":0,"isDirectory":true,"isEpub":false}
]
```

Hidden dotfiles are omitted unless the device setting `showHiddenFiles` is
enabled. `System Volume Information` and `XTCache` are always hidden/protected.

The saved-credential stores (`/.crosspoint/wifi.json`, `opds.json`,
`koreader.json`) can never be downloaded, uploaded, renamed, moved, deleted or
written by a plugin over the network, however the path is spelled.

### `GET /download`

Downloads a file from the SD card.

```bash
curl -OJ "http://flyleaf.local/download?path=/Books/MyBook.epub"
```

Query parameters:

| Parameter | Required | Description |
|-----------|----------|-------------|
| `path` | Yes | File path to download |

Protected dotfiles, `System Volume Information`, `XTCache`, and the credential
stores cannot be downloaded. EPUB files are served as `application/epub+zip`; other files use
`application/octet-stream`.

### `POST /upload`

Uploads a file with HTTP multipart form data.

```bash
curl -X POST -F "file=@mybook.epub" "http://flyleaf.local/upload?path=/Books"
```

Query parameters:

| Parameter | Required | Default | Description |
|-----------|----------|---------|-------------|
| `path` | No | `/` | Destination directory |
| `overwrite` | No | off | `1` or `true` replaces a file with the same name |

Successful response:

```text
File uploaded successfully: mybook.epub
```

Notes:

- Without `overwrite`, an existing file with the same name is kept and the
  request fails with `400` "File already exists: <name>".
- With `overwrite`, the upload is written to `<name>.part` and replaces the
  existing file only when it is complete, so a failed upload keeps the old file.
  The card needs free space for both copies while the upload runs. A file
  already named `<name>.part` is replaced. If a folder has the name, the
  request fails with `400` "A folder with this name already exists: <name>".
- EPUB cache data for the uploaded path is cleared after a successful upload.
- Uploading a book file (`.epub`, `.txt`, `.md`, `.xtc`), here or through the
  WebSocket upload, marks the Library index stale, so the book appears the next
  time the Library opens. Hidden files and folders (names that start with `.`)
  don't mark it.
- HTTP upload uses a 4 KB write buffer before flushing to the SD card.

### `POST /mkdir`

Creates a folder.

```bash
curl -X POST -d "name=NewFolder&path=/" http://flyleaf.local/mkdir
```

Form parameters:

| Parameter | Required | Default | Description |
|-----------|----------|---------|-------------|
| `name` | Yes | - | New folder name |
| `path` | No | `/` | Parent folder |

### `POST /rename`

Renames a file.

```bash
curl -X POST -d "path=/Books/old.epub&name=new.epub" http://flyleaf.local/rename
```

Form parameters:

| Parameter | Required | Description |
|-----------|----------|-------------|
| `path` | Yes | Existing file path |
| `name` | Yes | New file name, not a path |

Only files can be renamed through this endpoint. The old EPUB cache path is
cleared before the rename.

### `POST /move`

Moves a file into an existing folder.

```bash
curl -X POST -d "path=/Books/mybook.epub&dest=/Read" http://flyleaf.local/move
```

Form parameters:

| Parameter | Required | Description |
|-----------|----------|-------------|
| `path` | Yes | Existing file path |
| `dest` | Yes | Existing destination folder |

Only files can be moved through this endpoint. The old EPUB cache path is
cleared before the move.

### `POST /delete`

Deletes one or more files or empty folders.

```bash
curl -X POST -d "path=/Books/mybook.epub" http://flyleaf.local/delete
curl -X POST -d 'paths=["/Books/old.epub","/OldFolder"]' http://flyleaf.local/delete
```

Form parameters:

| Parameter | Required | Description |
|-----------|----------|-------------|
| `path` | Yes, unless `paths` is provided | Single path to delete |
| `paths` | Yes, unless `path` is provided | JSON array of paths to delete |

`System Volume Information`, `XTCache` and the saved-credential stores cannot be
deleted. Hidden items (names that start with `.`) can be deleted. Non-empty
folders are rejected. EPUB cache data for deleted files is cleared.

## Settings API

### `GET /api/settings`

Returns a streamed JSON array of editable settings. Each item contains common
fields plus type-specific fields.

```bash
curl http://flyleaf.local/api/settings
```

Example item:

```json
{
  "key": "fontSize",
  "name": "Reader Font Size",
  "category": "Reader",
  "type": "enum",
  "value": 1,
  "options": ["12 pt", "14 pt", "16 pt", "18 pt"]
}
```

`value` is always an index into `options`, never the option's text. The
`fontSize` options depend on the selected family. A `.cpfont` family installed
at 10/12/14 pt offers those three sizes. TTF/OTF/TTC families offer the
standard 12/14/16/18 pt sizes. The `fontFamily` and `dictionaryName` options
also depend on the SD card contents.

Types:

| Type | Extra fields |
|------|--------------|
| `toggle` | `value` (`0` or `1`) |
| `enum` | `value`, `options` |
| `value` | `value`, `min`, `max`, `step` |
| `string` | `value` |

The font-family setting includes SD-card font families when they are installed.

### `POST /api/settings`

Applies a partial settings update from a JSON object.

```bash
curl -X POST \
  -H "Content-Type: application/json" \
  -d '{"fontSize":2,"showHiddenFiles":1}' \
  http://flyleaf.local/api/settings
```

Successful response:

```text
Applied 2 setting(s)
```

## Tasks API

One route, `/api/tasks`, with the method choosing the action. The Tasks file is read from the SD card on every request.
The Task id goes in the query (`?id=`), and so does the optional save time for `DELETE` (`?u=`).

Task JSON:

```json
{
  "id": "01KB2M9Q3X7A4F2H",
  "title": "Water plants",
  "due": "2026-12-24",
  "rep": {"every": 3},
  "done": false,
  "doneAt": 0,
  "tickUndoable": false,
  "pinned": false,
  "created": 1790000000,
  "updated": 1790000000,
  "version": 2,
  "readOnly": false
}
```

`due` is a local `YYYY-MM-DD` day or `null`. `rep` is `null` for a plain Task, otherwise exactly one of:

| Rule | Meaning |
|------|---------|
| `{"every":N}` | Every N days (1-365), counted from the due date |
| `{"wd":[0,3]}` | On these weekdays, Monday = 0 to Sunday = 6, whatever day the week starts on |
| `{"md":31}` | On this day of the month (1-31); short months use their last day |

Whitespace is allowed anywhere inside the rule. A recurring Task always has a due date and is never done: ticking it
moves `due` to the next occurrence.

### `GET /api/tasks`

Returns `{"tasks":[...]}`, streamed.

### `POST /api/tasks`

Creates a Task from `{"title"(required),"due"?,"rep"?,"pinned"?}`. Answers `201` with the Task. A rule without a
`due` takes the first occurrence on or after today.

```bash
curl -X POST -H "Content-Type: application/json" \
  -d '{"title":"Water plants","rep":{"every":3}}' \
  http://flyleaf.local/api/tasks
```

### `PUT /api/tasks?id=<id>`

Changes any of `title`, `due` (`null` clears), `rep` (`null` clears the rule), `pinned` and `done`, plus `u` (the
save's updated time in UTC epoch seconds; last write wins). `"done":true` on a recurring Task rolls its due date
forward instead. Setting a rule on a done Task reopens it. `{"rep":null}` on a Task without a rule changes nothing.
Answers `200` with the Task.

### `DELETE /api/tasks?id=<id>[&u=<time>]`

Answers `200 {"deleted":true,"id":"..."}`.

### Errors

Errors are `{"error":"<code>","message":"..."}`.

| Status | `error` | When |
|--------|---------|------|
| 400 | `bad_title`, `bad_due`, `bad_u`, `bad_pinned`, `bad_done` | A field has the wrong type or value |
| 400 | `bad_rep` | `rep` is not `null` or one of the three rules above, or a number is out of range |
| 400 | `no_changes` | A `PUT` that changes nothing |
| 403 | `newer_schema` | The Task was written by newer firmware: read-only |
| 404 | `not_found` | No such Task |
| 409 | `no_clock` | The device clock is not set and the request needs today: a rule without a due date, or ticking a recurring Task |
| 409 | `cap_reached` | Too many open Tasks (500) |
| 409 | `due_out_of_range` | Ticking a recurring Task would move its due date past 9999-12-31; nothing changed |
| 409 | `stale` | A newer save already exists; the body carries the current Task |

Plain Tasks can still be ticked without a clock.

## Habits API

`/api/habits` follows the Tasks API (one route, the method chooses the action, `?id=` and `?u=` in the query). Once a
request has passed the method check (and, for `/api/habits/tick`, has `?id=` and a body) and the Habits file has
been read, the response carries the device's Day in an `X-Device-Day` header and its UTC offset in seconds in an
`X-Device-Utc-Offset` header while its clock is set. Earlier errors (`405`, `400 bad_json`, `500 io_error`) have
no headers. `/api/tasks` sends the same two headers, so a page can tell which Day a `doneAt` falls on. `tickUndoable` is true for a recurring Task whose last tick still stands (its due date and rule were not edited since); together with `doneAt`'s Day it tells a Task ticked today.

### `GET /api/habits`

Returns `{"day":"YYYY-MM-DD"|null,"today":{"read":N|null,"focus":N|null}|null,"weekStart":N,"habits":[...]}`, streamed. `day` is
the device's Day (`null` while the clock is unset). `today` holds the Day's Reading minutes and completed Focus
Sessions, counted like the Linked Habit check; `weekStart` is the weekday that opens the week in the device's
**Week starts on** setting (0 Monday, 6 Sunday, 5 Saturday), so pages can order weekdays like the device; a total that cannot be read is `null`, and `today` is `null` while
the clock is unset. Each Habit also carries `week` (the last 7 Days, oldest first, ending today; `true` = Ticked) and `streak`
(the current streak, counted like the device's Habit calendar). `best` is the best streak as the Habit calendar
shows it: the stored best, or the current streak when that is longer (reading never changes the stored value).
Without a date `week` is all `false` and `streak` is 0. When a month of Ticks cannot be read, `week` and
`streak` are `null` (unknown, not unticked) and `best` is the stored best; a month with no Ticks file is just
empty.

### `POST /api/habits/tick?id=<id>`

Body `{"on":true|false[,"day":"YYYY-MM-DD"]}`. Ticks or unticks today only: any other `day` answers `400 bad_day`.
Answers `200` with the Habit's JSON including `week` and `streak`.

| Status | `error` | When |
|--------|---------|------|
| 400 | `bad_on`, `bad_day` | `on` is not a boolean, or `day` is not today |
| 404 | `not_found` | No such Habit |
| 409 | `no_clock`, `clock_behind` | The device clock is unset, or behind its newest Tick |

## Expenses API

One route, `/api/expenses`, with the method choosing the action. Expenses live in one file per month of their Day, so
the list is one month (`?month=YYYY-MM`, default this month; the default needs the clock). `PUT` and `DELETE` need
`?id=` and `?month=` (the month the Expense is in now). `DELETE` also takes the optional save time `?u=`.

Expense JSON:

```json
{
  "id": "01KB2M9Q3X7A4F2H",
  "amount": 25000,
  "cur": "IDR",
  "fmt": {"code":"IDR","symbol":"Rp","after":false,"space":true,"thousands":".","decimal":"","decimals":0},
  "cat": "Food",
  "note": "lunch",
  "at": 1790000000,
  "day": "2026-09-21",
  "created": 1790000000,
  "updated": 1790000000,
  "version": 1,
  "readOnly": false
}
```

`amount` is a whole number in the **smallest unit** of the Expense's own currency `cur` (rupiah for IDR, cents for USD,
so `450` is $4.50), 1 to 999999999 for every currency. `cur` is the ISO code the Expense was saved in and never
changes. `fmt` describes how to show it (`symbol`, whether it comes `after` the number, a `space` after/before
it, the `thousands` and `decimal` marks, and `decimals`); a currency the device does not know has its code as
`symbol`, no marks and `decimals` 0. Clients format from `fmt` and keep no table of their own. `cat` is 1 to 24 bytes, `note` up to 80 bytes (both sent too long are
refused, not cut). `day` is a local `YYYY-MM-DD`: today or up to 12 months back, never in the future.

### `GET /api/expenses[?month=YYYY-MM]`

Returns `{"month":"2026-09","currency":{...},"total":3500,"other":2,"expenses":[...]}`, newest Day first, streamed.
`currency` is the currency selected on the device (same shape as `fmt`). `total` adds up only the Expenses saved in
it; `other` counts the month's Expenses in other currencies, which are listed but never added to `total`.

### `POST /api/expenses`

Creates an Expense from `{"amount"(required),"cat"(required),"note"?,"day"?,"cur"?}`; `day` defaults to today,
`cur` to the currency selected on the device (a code from the device's table, else `400 bad_cur`). `amount` is in
that currency's smallest unit. Answers `201` with the Expense. Needs the device clock.

```bash
curl -X POST -H "Content-Type: application/json" \
  -d '{"amount":25000,"cat":"Food","note":"lunch"}' \
  http://flyleaf.local/api/expenses
```

### `PUT /api/expenses?id=<id>&month=YYYY-MM`

Changes any of `amount`, `cat`, `note` (`""` clears) and `day`, plus `u` (the save's updated time in UTC epoch
seconds; last write wins). A `day` in another month moves the Expense: it keeps its id and shows only in the new
month. `amount` is in the Expense's own currency; `cur` cannot be changed (a valid `cur` is ignored). Answers `200` with the Expense.

### `DELETE /api/expenses?id=<id>&month=YYYY-MM[&u=<time>]`

Answers `200 {"deleted":true,"id":"..."}`.

### Errors

Errors are `{"error":"<code>","message":"..."}`.

| Status | `error` | When |
|--------|---------|------|
| 400 | `bad_amount`, `bad_cat`, `bad_note`, `bad_day`, `bad_cur`, `bad_u`, `bad_month` | A field has the wrong type, length or value |
| 400 | `no_changes` | A `PUT` that changes nothing |
| 403 | `newer_schema` | The Expense was written by newer firmware: read-only |
| 404 | `not_found` | No such Expense in that month |
| 409 | `no_clock` | The device clock is not set: nothing is saved |
| 409 | `stale` | A newer save already exists; the body carries the current Expense as `expense` |

Downgrade caveat: amounts used to be whole rupiah with no `cur`. They are unchanged for IDR, but an Expense saved in
another currency stores minor units (cents) in the same `amount` field, which firmware from before the Currency
setting reads as rupiah and would show wrongly.


## Expense Categories API

One route, `/api/expense-categories`. The Categories are the picker list the device offers (at most 24, paged 12 at a time
on the device). **Other** is always there, always last, and can't be renamed or deleted. Renaming or deleting a Category
never changes past Expenses: they keep the name they were saved with. Every call needs the device clock.

Every success answers with the whole list, in picker order:

```json
{"max":24,"categories":[{"id":"01KB2M9Q3X7A4F2H","name":"Food","locked":false},{"id":"...","name":"Other","locked":true}]}
```

| Call | Body | Answers |
|------|------|---------|
| `GET /api/expense-categories` | | `200` the list |
| `POST /api/expense-categories` | `{"name"}` | `201` the list |
| `PUT /api/expense-categories?id=<id>` | `{"name"}` | `200` the list |
| `PUT /api/expense-categories` | `{"ids":[...]}`: every id except Other's, once each, in the new order (one save) | `200` the list |
| `DELETE /api/expense-categories?id=<id>` | | `200` the list |

`name` is 1 to 24 bytes without control characters; names are unique ignoring ASCII case, and "Other" is taken.

| Status | `error` | When |
|--------|---------|------|
| 400 | `bad_name`, `duplicate_name`, `bad_order`, `bad_json`, `missing_id` | Bad or duplicate name, a reorder that is not a permutation, a bad body |
| 403 | `other_locked`, `newer_schema` | Rename or delete of Other; a Category written by newer firmware |
| 404 | `not_found` | No such Category |
| 409 | `cat_cap`, `no_clock` | 24 Categories already; the clock is not set |
## Font Management API

### `GET /api/fonts`

Lists installed SD-card font families. On devices that load TTF/OTF/TTC files,
these families appear with `sizes: [0]`. The `0` means that the font file has
no fixed point size; the reader offers 12, 14, 16, and 18 pt.

```bash
curl http://flyleaf.local/api/fonts
```

Response:

```json
{
  "maxFamilies": 128,
  "families": [
    {
      "name": "Literata",
      "sizes": [12, 14, 16, 18],
      "files": [
        {"name": "Literata_12.cpfont", "size": 123456}
      ]
    }
  ]
}
```

### `POST /api/fonts/upload`

Uploads one font file into a family folder: `.cpfont`, or `.ttf`/`.otf` on devices
with external RAM (`vectorFonts: true` in `GET /api/fonts`).

```bash
curl -X POST \
  -F "family=Literata" \
  -F "file=@Literata_12.cpfont" \
  http://flyleaf.local/api/fonts/upload
```

The handler validates the family name, filename extension, and magic bytes
(`CPFONT`, or a TrueType/OpenType header for `.ttf`/`.otf`) before accepting the
file.

Successful response:

```json
{"ok":true}
```

### `POST /api/fonts/delete`

Deletes an installed font family.

This endpoint removes family subfolders. To remove a loose TTF/OTF/TTC file
from a font root, delete the file from the SD card instead.

```bash
curl -X POST \
  -H "Content-Type: application/json" \
  -d '{"family":"Literata"}' \
  http://flyleaf.local/api/fonts/delete
```

Successful response:

```json
{"ok":true}
```

## OPDS Server API

### `GET /api/opds`

Lists saved OPDS servers. Passwords are never returned.

```bash
curl http://flyleaf.local/api/opds
```

Response:

```json
[
  {
    "index": 0,
    "name": "My Catalog",
    "url": "http://calibre.local:8080/opds",
    "username": "reader",
    "hasPassword": true
  }
]
```

### `POST /api/opds`

Adds or updates an OPDS server. Include `index` to update an existing entry.
If `password` is omitted during an update, the existing password is preserved.

```bash
curl -X POST \
  -H "Content-Type: application/json" \
  -d '{"name":"My Catalog","url":"http://calibre.local:8080/opds","username":"reader","password":"secret"}' \
  http://flyleaf.local/api/opds
```

### `POST /api/opds/delete`

Deletes an OPDS server by index.

```bash
curl -X POST \
  -H "Content-Type: application/json" \
  -d '{"index":0}' \
  http://flyleaf.local/api/opds/delete
```

## Wi-Fi Credential API

### `GET /api/wifi`

Lists saved Wi-Fi networks. Passwords are never returned.

```bash
curl http://flyleaf.local/api/wifi
```

Response:

```json
[
  {
    "index": 0,
    "ssid": "HomeWiFi",
    "hasPassword": true,
    "isLastConnected": true
  }
]
```

### `POST /api/wifi`

Adds or updates a saved Wi-Fi network. Include `index` to update an existing
entry. If `password` is omitted during an update, the existing password is
preserved.

```bash
curl -X POST \
  -H "Content-Type: application/json" \
  -d '{"ssid":"HomeWiFi","password":"secret"}' \
  http://flyleaf.local/api/wifi
```

### `POST /api/wifi/delete`

Deletes a saved Wi-Fi network by index.

```bash
curl -X POST \
  -H "Content-Type: application/json" \
  -d '{"index":0}' \
  http://flyleaf.local/api/wifi/delete
```

## WebSocket Upload

### Port 81

The WebSocket path is used for fast binary uploads from the file manager and
Calibre plugin workflows.

Connection:

```text
ws://flyleaf.local:81/
```

Protocol:

1. Client sends text: `START:<filename>:<size>:<path>`
2. Server replies `READY`
3. Client sends binary chunks
4. Server sends `PROGRESS:<received>:<total>` every 64 KB or at completion
5. Server sends `DONE` when complete or `ERROR:<message>` on failure

Example session:

```text
Client -> START:mybook.epub:1234567:/Books
Server -> READY
Client -> [binary chunk]
Server -> PROGRESS:65536:1234567
...
Server -> DONE
```

Error messages include:

| Message | Cause |
|---------|-------|
| `ERROR:Upload already in progress` | A second upload was started before the first completed |
| `ERROR:Invalid START format` | Malformed START message or invalid size token |
| `ERROR:Failed to create file` | Destination file could not be opened |
| `ERROR:No upload in progress` | Binary data arrived without a matching START |
| `ERROR:Upload overflow` | Client sent more bytes than declared |
| `ERROR:Write failed - disk full?` | SD write failed |
| `ERROR:File already exists: <name>` | A file with that name exists; WebSocket uploads never replace files |

Incomplete WebSocket uploads are deleted on disconnect or error.

## WebDAV

The same HTTP server registers a WebDAV-compatible handler for file manager clients.

Supported methods:

```text
OPTIONS, GET, HEAD, PUT, DELETE, PROPFIND, MKCOL, MOVE, COPY, LOCK, UNLOCK
```

Notes:

- `PUT` writes to a temporary `.davtmp` file first, then renames it into place.
- Protected paths are rejected.
- `LOCK` and `UNLOCK` are accepted for client compatibility only. The server
  does not implement full WebDAV Class 2 locking semantics such as persistent
  locks or lock discovery.

## UDP Discovery

The server listens on UDP port `8134`. When it receives the text payload
`hello`, it replies to the sender with:

```text
crosspoint (on <hostname>);81
```

The final field is the WebSocket upload port.

## Network Modes

### Station Mode (STA)

- Device joins an existing 2.4 GHz Wi-Fi network.
- `flyleaf.local` is advertised with mDNS when available.
- `/api/status` returns `"mode": "STA"` and RSSI in dBm.

### Access Point Mode (AP)

- Device creates an open hotspot named `Flyleaf`.
- The device shows a Wi-Fi QR code and URL QR code.
- The fallback IP is typically `192.168.4.1`.
- `/api/status` returns `"mode": "AP"` and `"rssi": 0`.
- The hotspot's DNS answers every name with the device's IP. A `GET` or `HEAD`
  request whose `Host` is any other domain name (not an IP address, a `.local`
  name or a single-label name such as `crosspoint`) gets
  `302 Location: http://<AP IP>/`, so phones and computers can open the home
  page as a captive portal. Other methods are not redirected.

### Calibre Wireless

Calibre Wireless starts the same web server in STA mode and displays setup
instructions plus WebSocket upload progress on the device screen.

## Plugin API

Device capabilities for browser-side SD plugins (`plugin.js`). Plugins normally
reach these through the plugin host wrappers in `/js/plugin-host.js`
(`api.relay`, `api.crypto`, `api.fetchToSd`, `api.writeFile`); the raw
contracts are below. Outbound TLS is encrypted but the peer is not verified
(the transport ships no CA bundle).

### `GET /api/plugins`

Installed plugins that ship a `plugin.js`:
`[{"name":"<folder>","dir":"<root>/<folder>","title":"<title>","mount":"settings"}, ...]`.
`dir` is where the plugin is installed (plugins keep their own files there);
`title` and `mount` come from the plugin's `manifest.json` when present.
Mount `settings` (the default) shows the card on the Plugins page (`/plugins`);
mount `files` shows it in the File Manager.

### `GET /plugin?name=<plugin>&file=<file>`

Serves one file from the plugin's folder (first root holding that name). Both
parameters must be single path components (no `/`, `\`, or `..`); 404 when
the plugin, file, or a directory is requested; 500 when the file cannot be read.

Successful responses carry an `ETag` (MD5 of the file contents) and
`Cache-Control: no-cache`, so a browser keeps the file and checks it again on
each load. A request whose `If-None-Match` matches gets `304` with no body.

### `POST /api/relay`

Makes an outbound HTTP(S) request for a plugin (any method; browsers can't, due
to CORS). Body: `{"plugin":"<name>","method":"GET","url":"https://...","headers":{...},"body":"..."}`.

- **Success:** `200` with the upstream body verbatim. The upstream status is
  in the `X-Relay-Status` response header, and its headers in `X-Relay-Headers`
  as JSON `[["name","value"], ...]` in receive order, duplicates kept (every
  `Set-Cookie`). `api.relay()` resolves to `{status, headers, body}`.
- **Redirects** are not followed: a 3xx comes back with its `location` header.
- **Limits:** the upstream body is capped at 32KB; larger payloads belong on
  `/api/fetch`.
- **Errors:** `400 {"error":"missing plugin/url"}`; `502 {"error":"relay failed; ..."}`
  for a transport failure, a truncated body, a body over the cap, or low memory
  (the device log names which).

### `POST /api/crypto`

Stateless wolfSSL primitives. Body `{"op":"<op>", ...}`; binary fields are
base64 in both directions, each at most 64KB encoded. Replies are `200` with
the result fields, or `200 {"error":"..."}`.

| `op` | Request fields | Result |
| --- | --- | --- |
| `random` | `len` (default 16, max 4096) | `data` |
| `sha1` | `data` | `data` (20 bytes) |
| `sha256` | `data` | `data` (32 bytes) |
| `aesenc` | `key`, `iv` (16 bytes each), `data` | `data`: AES-128-CBC with PKCS#7 padding |
| `aesdec` | `key`, `iv`, `data` (block-aligned) | `data`: AES-128-CBC, padding left in place |
| `keygen` | none | `public` (SPKI DER), `private` (PKCS#8 DER): RSA key pair |
| `pubencrypt` | `cert` (X.509 DER), `data` | `data`: RSAES-PKCS1-v1_5 to the certificate's key |
| `sign` | `private` (PKCS#8 DER), `hash` (20 bytes) | `data` (128 bytes): raw RSA signature |
| `rsadec` | `private` (PKCS#8 DER), `data` (one modulus block) | `data`: raw RSA private-key result, padding left in place |
| `pkcs12` | `data` (the bundle), `password` | `key`, `cert` (DER) |

### `POST /api/book-key`

Stores a protected book's content key for the reader. Body:
`{"path":"/abs/book.epub","key":"<base64, 16 bytes>","expires":<epoch seconds, optional>}`.
The device wraps the key with AES-256-GCM under a key derived from its NVS
secret and writes `<path>.key`; the header (including `expires`) is
authenticated, so the file only opens on this reader and its loan date cannot
be edited. The reader enforces `expires` when the book opens.

- **Success:** `200 {"ok":true}`.
- **Errors:** `400 {"error":"bad path/key"}`; `500 {"error":"cannot store key"}`.

### `POST /api/fetch`

Downloads a URL straight to SD, so a large body never passes through the
browser. Body: `{"plugin":"<name>","url":"...","dest":"/abs/path","headers":{...},"offset":0,"maxBytes":0}`,
plus optional `"method"` (`GET`, `POST`, `PUT`, `PATCH`, or `DELETE`; default
`GET`) and `"body"` (a string, at most 4KB).

- A request with a method other than GET, or with a non-empty body, is sent once: it is
  never replayed, and `offset`/`maxBytes` must be 0. A 3xx answer is not
  followed; it fails with `error:"http status"`. Use it for APIs that answer a
  POST with a large file. Such a request is not split into segments, so if the
  browser connection drops on a very large answer, check whether `dest` was
  installed.

- `dest` must be absolute with no `..`; missing parent folders are created.
- The transfer is staged in `<dest>.part` and replaces `dest` only when the
  whole body has arrived, so a failed update keeps the previous file.
- Installing a book file (`.epub`, `.txt`, `.md`, `.xtc`) marks the Library
  index stale, so the book appears the next time the Library opens. Requests
  that end with `complete:false`, failed transfers, other file types, and
  hidden files or folders (names that start with `.`) don't mark it.
- A GET without a body follows up to 5 redirects. `headers` (typically the plugin's
  `Authorization`) are sent only while the target keeps the starting URL's
  scheme, host, and port; a redirect elsewhere, including https→http, gets none.
- For a GET without a body, an answer cut short mid-transfer resumes on its own
  with a Range request.
- **Segments:** `maxBytes` (at most 4MB) ends the request after that many
  bytes with `complete:false`; send the next request with `offset` set to the
  returned `bytes` to continue the same `.part`. `api.fetchToSd()` does this
  loop, keeping each browser request short.
- A long transfer answers early with `200` chunked and sends whitespace every
  5s to keep the browser connection open; the JSON result follows at the end.
- **Result:** `{"status":200,"bytes":N,"complete":true,"total":N}` (`total`
  when the server reported a size). `status` is the upstream HTTP status, or
  -1 when no answer arrived. `error` is set to `transport failure`,
  `http status`, or `sd write failed` when the file was not installed. A failed
  answer may include `body`, up to its first 512 bytes (never ending in a cut
  UTF-8 character); currently only requests sent with a method other than GET
  or a non-empty body include it.
- **Errors:** `400 {"error":"bad url/dest"}`; `400 {"error":"unsupported method"}`;
  `400 {"error":"method must be a string"}`;
  `400 {"error":"body must be a string"}`; `400 {"error":"body over 4KB"}`;
  `400 {"error":"offset and maxBytes need a GET without a body"}`;
  `409 {"error":"offset mismatch","bytes":N}`
  when `offset` does not match the `.part` size; `502 {"error":"sd write failed" |
  "range unsupported" | "download truncated","bytes":N,"complete":false}`.

### `POST /api/plugin-fs?plugin=<name>&path=<abs path>`

Writes one small file to SD. The content is sent as a multipart file part
(`api.writeFile()` builds it), so binary data, including NUL bytes, arrives
intact. It streams to `<path>.tmp` and replaces `path` only after a complete,
non-empty body. `path` must be absolute, without `..`, and not a credential
store. A plugin keeps its own files in its install folder (`api.dir`). As with
`/api/fetch`, writing a book file marks the Library index stale.

- **Success:** `200 {"ok":true,"bytes":N}`.
- **Errors:** `400` (`bad path`, `empty body`, `missing file part`,
  `upload aborted`); `413 {"error":"too large"}` over 256KB; `500
  {"error":"cannot write" | "sd write failed"}`. The previous file is kept on
  every error.

## Plugin Job Queue

External systems trigger SD-plugin actions without the web UI. The firmware
stores opaque `{plugin, action, args}` blobs (fixed 6-slot pool; args/result
< 192 bytes JSON); an open page hosting the plugin executes them. See
`docs/sd-plugins.md` for the full contract.

### `POST /api/plugin-jobs`

```bash
curl -X POST http://flyleaf.local/api/plugin-jobs \
  -d '{"plugin":"<name>","action":"<action>","args":{"path":"/Books/somefile"}}'
# -> {"id":3}         (503 {"error":"job queue full"} when all slots busy)
```

### `GET /api/plugin-jobs/claim?plugin=<name>`

Executor-side (used by the plugin host page): returns the next pending job
`{"id":3,"claim":7,"action":"<action>","args":{...}}` and marks it running, or `{"id":0}`.
A running job whose lease expires returns to pending and gets a new `claim` when re-claimed.

### `POST /api/plugin-jobs/complete`

Executor-side: `{"id":3,"claim":7,"ok":true,"result":{...}}` -> `{"ok":true}`. The `claim`
must match the one from the claim response; a stale claim (the lease expired and another
executor re-claimed the job) gets `409 {"error":"stale claim"}` and changes nothing.

### `GET /api/plugin-jobs/status?id=<n>`

```bash
curl "http://flyleaf.local/api/plugin-jobs/status?id=3"
# -> {"id":3,"state":"done","result":{"title":"...","dest":"/Books/Book.epub"}}
```

States: `pending`, `running`, `done`, `error`, `unknown` (slot recycled —
poll promptly after completion).

### `GET /plugins-run`

Headless executor page: loads every plugin with its UI hidden so registered
actions run. Keep it open (browser tab or embedded webview) while jobs are
queued; jobs enqueued with no page open stay pending until one opens.
