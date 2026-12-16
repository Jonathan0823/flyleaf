# Port the CrossPoint 2.1.0 reader engine: plan

Status: **draft, not started.** Nothing below has been built or run on a device yet.
Source: CrossPoint `2.1.0` (`67cd59b8`), from base `2.0.0` (`42d58daa`). FreeInk SDK upstream pin `f588436f`.

## Goal

Get CrossPoint 2.1.0's reader speed and reader fixes onto the Sticky without merging all of 2.1.0.
We port upstream code; we don't write it again. The main thing we want is speed.

Wanted:
- Faster page rendering on PSRAM boards (`d2270389`), faster image rendering on ESP32-S3 (`7286c815`),
  up to four page turns queued (`c584cb67`), reuse of the open EPUB archive (`1a9fdc10`),
  smaller built-in font tables (`7e147644`), TTF optimizations (`36b9430e`, `e70e3f1a`, `d1fda4e6`),
  gray-pass and BMP speed-ups (`853b1242`, `63d1a5b9`), 5 KB more heap while the web server runs (`2ec01c96`).
- Reader fixes: kerning applied twice, em-dash line wrapping, headings getting hyphenated,
  resuming from KOReader XPointers, safer EPUB caching, embedded `@font-face` fonts, Indic and more CJK text,
  dictionary fixes.

## What we found (2026-12-16)

1. **Flyleaf never changed the reader engine.** `lib/Epub`, `lib/GfxRenderer` (except one line in
   `Bitmap.h`), the `lib/EpdFont` code, `lib/Utf8` and the image converters are still exactly CrossPoint 2.0.0.
   So these libraries can be replaced with their 2.1.0 versions without losing any Flyleaf code.
2. **Picking commits one by one doesn't work.** Of 27 test cherry-picks, 8 applied cleanly. The other 19
   conflicted in files Flyleaf never edited, because each commit depends on earlier upstream commits that weren't picked.
3. **The engine needs a newer SDK.** 2.1.0's `GfxRenderer` calls `HalDisplay::grayscaleRevert`,
   `displayRetainedGrayscaleOverlay` and `displayWindow`. Flyleaf's HAL doesn't have these. They pass
   through to FreeInk SDK `EInkDisplay` methods that exist only in the newer SDK.
4. **Updating the SDK fork is small.** `Jonathan0823/freeink-sdk` is 11 commits on top of `5e94fe74`
   (the 2.0.0 pin), affecting FreeInkUI lists and headers and SecureNet. Upstream has added 238 commits since.
   A test merge conflicts in 4 files: `SecureHttpClient.h`, the `WiFiClient.h` test stub, `list.h` and
   `test_freeinkui.cpp`.
5. **The SDK update matters for the Sticky in its own right.** The Sticky uses the SSD1677 driver.
   Upstream sped up SSD1677 text AA page turns (`e06a010f`), fixed AA state after a window (`52287edb`),
   limited the Sticky's Wi-Fi to 17 dBm and its SD clock to 20 MHz (`76ae7fe1`), and reworked `InputManager`.
6. **Font format change.** `7e147644` changes `EpdFontData` and adds a build step
   (`share_builtin_tables.py`). Flyleaf's own generated `notoui_*` and `notoui_clock_*` headers must be
   regenerated with the new scripts.
7. **App code has to be updated by hand.** 60 upstream commits touch the engine, and 30 of those also change
   `src/`. Flyleaf also changed some of the same app files: `EpubReaderActivity.cpp` (36 lines), `SdCardFontSystem.cpp` (31),
   `main.cpp` (130), `SleepActivity.cpp` (139), `HomeActivity.cpp` (280), `MappedInputManager.cpp` (2),
   `ReaderUtils.h` (10), `LibraryListActivity.cpp` (64).

## Scope

**In:** SDK fork update, the HAL parts the SDK and engine need, the engine libraries below with their
host tests, regenerated fonts, and the `src/` changes from the 30 engine commits that need them.

Engine libraries to take as they are in 2.1.0: `Epub`, `GfxRenderer`, `EpdFont` (code and upstream
`builtinFonts`), `Utf8`, `MiniBidi`, `ImageOps` (new), `OtShaper` (new), `ZipFile`, `miniz`,
`InflateReader`, `Serialization`, `FsHelpers`, `PngToBmpConverter`, `JpegToBmpConverter`,
`GifToBmpConverter`, `BmpToBmpConverter`, `Txt`, `Xtc`, `LibraryIndex`, `KOReaderSync`.

**Out for now (see "Rest of 2.1.0"):** other boards, OPDS, plugins and web UI, sync on sleep,
new settings, CI, translations beyond the keys the ported code needs.

## Phases

Each phase ends with a green build, so it can be reviewed and reverted on its own.

### 0. Baseline
- Branch `feat/port-crosspoint-2.1.0-engine` from `main`.
- Record on the current `main`: `pio run -e sticky` app size against the 0x640000 slot, the host test results,
  and on the device: time to open a sample EPUB, page-turn time (text page, image page), and free heap in the reader.
  Without these numbers we can't show the speed gain.
- Pick a fixed set of test books: plain Latin text, images, CJK, an EPUB with embedded fonts,
  one with a KOReader progress record.

### 1. SDK fork (in `Jonathan0823/freeink-sdk`)
- Branch from upstream `f588436f`, replay the 11 Flyleaf commits, resolve the 4 conflicts.
- Run the SDK host tests (FreeInkUI, SecureNet, FreeInkDisplay).
- Done when: the fork branch passes its tests. Its PR is merged in the fork before phase 2 changes the pin.

### 2. HAL and submodule pin (Flyleaf)
- Point `freeink-sdk` at the new fork commit.
- Take 2.1.0's `HalDisplay.{h,cpp}` and add back Flyleaf's two-line change to each.
- From `HalGPIO`, `HalSystem`, `HalStorage` and `HalPowerManager`, take only what the new SDK or engine needs.
  Keep Flyleaf's `HalClock`, `HalPowerManager` changes, `HalTiltSensor`, `HalBuzzer`, `CuePattern` and `IdleSleepPolicy`.
- Done when: `pio run -e sticky` and `simulator_sticky` build with the **old** engine, and Flyleaf features still work in the simulator.

### 3. Engine libraries
- Copy the libraries listed under Scope from `2.1.0`, plus their `test/` folders and `test/CMakeLists.txt` entries.
- Add back the one-line `Bitmap.h` change.
- Add the `platformio.ini` lines the engine commits need (the `share_builtin_tables.py` extra script, build flags).
- Done when: the host tests for the ported libraries pass. The firmware may not build yet (phase 5).

### 4. Fonts
- Apply Flyleaf's changes to `convert-builtin-fonts.sh`, `fontconvert.py` and `build-font-ids.sh` on top of the 2.1.0 versions.
- Regenerate `notoui_*` and `notoui_clock_*`, and check that `share_builtin_tables.py` covers them.
- Done when: `test_builtin_font_tables.py` and the font host tests pass, and UI text looks the same in the simulator.

### 5. App code
- For each of the 30 engine commits that touch `src/`, port only the `src/` changes the engine needs, oldest first.
  Commit them in groups (render/PSRAM, fonts, EPUB/cache, dictionary, page-turn queue, sleep/cover).
- Where Flyleaf changed the same file, keep Flyleaf's behaviour and adapt the upstream change to it.
- Done when: `pio run -e sticky` and `simulator_sticky` build, and all host tests pass.

### 6. Check
- Host tests, a simulator smoke test, and the `sticky` size checked against phase 0 and the slot.
- On the device, with the phase 0 books: open time, page-turn time, image pages, built-in and SD fonts, CJK,
  embedded fonts, dictionary lookup, KOReader resume, sleep image, the Wi-Fi file server.
- Check Flyleaf features still work: Pomodoro, Today (Tasks, Habits), Expenses, Reading stats, both Home screens, OTA.
- Rules from `CLAUDE.md`: large new buffers go in PSRAM, allocation failures are handled, Wi-Fi and BLE never run together.

### 7. Docs and credit
- README and `FIRMWARE_EVALUATION.md`: say the reader engine and SDK come from CrossPoint 2.1.0 / FreeInk `f588436f`.
- Release notes for the next version, listing the ported upstream commits with credit.
- Update `.agents/rules/git-workflow.md` to describe porting instead of snapshot merges (see decisions).

## Risks

| Risk | Check |
|---|---|
| SDK `InputManager` and SSD1677 changes alter how the Sticky behaves | Device test in phase 2, before the engine changes |
| Flash: `OtShaper` and Indic data add code | Size after phases 3 and 5; drop Indic/`OtShaper` if it doesn't fit |
| More PSRAM/heap use from render caches | Measure free heap in the reader and with the web server on |
| A fix depends on a commit we left out | Phase 5 goes oldest first; any extra commit pulled in gets listed in the PR |
| Flyleaf reading stats rely on `ReaderSession` hooks | `ReaderSession.{h,cpp}` stays Flyleaf's; check stats on the device |

## Decisions for the owner

1. **Meaning of "port everything":** this plan ports the engine plus the SDK/HAL it needs now, and the
   rest of 2.1.0 later, group by group. Or should all of 2.1.0 be ported in this effort?
2. **Indic (`OtShaper`) and `@font-face`:** keep them if they fit in flash, or leave them out to save space?
3. **`KOReaderSync`:** the XPointer fix is here, but this library also has sync-on-sleep groundwork. Take the whole library?
4. **Git rule:** we're porting rather than merging snapshots. Should an `upstream-snapshots` 2.1.0 commit still be recorded for reference?
5. **PR shape:** one PR in the SDK fork, then one Flyleaf PR per phase (recommended), or one large Flyleaf PR?

## Rest of 2.1.0 (later, one decision per group)

| Group | Suggestion |
|---|---|
| Sync on sleep, reading sessions, bookmarks sync | Compare with Flyleaf Reading stats first; may replace or overlap them |
| Keypad for Go to %, show file extensions, orient side buttons, reorder controls | Small UI changes, take if wanted |
| Custom UI font, "only opened books" Recent tab | Optional |
| OPDS moved into File Transfer, OPDS fixes | Only if OPDS is used on the Sticky |
| Plugins and web UI fixes, WebDAV credential block | Take the security fix (`block credential stores over WebDAV`); the rest optional |
| Power-button gesture fixes, sleep and frontlight timing | Check against Flyleaf's `IdleSleepPolicy` first |
| Other boards (EEGO A4, Picco, OnePage C61, Waveshare), VCOM | Skip |
| CI workflows, translations | Skip, except translation keys the ported code uses |
