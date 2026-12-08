# Flyleaf — Phase 0 firmware evaluation

Status: **Phase 0 gate confirmed by the owner on 2026-12-04.** Desk checks, flash/recovery (#5) and hardware checks (#6) done; power baseline deferred to Phase 1. Owner confirms the exit gate.
Tracking: #3 (spec), #4 (this desk evaluation), #5 (backup/flash/recovery), #6 (hardware checks), #7 (submodule pin).
Evaluated: 2026-12-04, on WSL2 (Linux 6.6), branch `docs/phase0-evaluation` from `main` @ `4cb86d09`.

Status values: `pass` · `fail` · `pending` (needs the owner/hardware) · `skipped` / `deferred` (owner chose not to test yet) · `n/a`.
Nothing marked `pending` has been tested on a device. Hardware rows are filled only from owner reports.

## 1. Pinned revisions

| Item | Pin | Notes |
|---|---|---|
| Upstream | CrossPoint Reader **2.0.0**, `42d58daaabcf469a2e5e1ba871714fb9dcf51d29` | Import commit `d257b576` (unmodified snapshot) |
| FreeInk SDK (submodule) | `5e94fe7480f019c89fbf691aef87523eb1b46704` | Pinned by commit only; `.gitmodules` has no branch tracking (decided in #7) |
| Platform | pioarduino `platform-espressif32` **55.03.311** (URL pinned in `platformio.ini`) | |
| Arduino core / IDF | arduino-esp32 **3.3.11**, ESP-IDF **5.5.5** (libs `5.5.5+sha.b774170ff46`) | Resolved by the platform |
| Libraries | ArduinoJson 7.4.2, NimBLE-Arduino 2.5.1, Arduino-wolfSSL 5.7.2, PNGdec 1.1.6, AnimatedGIF `67cfaca`, JPEGDEC `8628297` | Versions/SHAs pinned in `platformio.ini` |
| Build-time patches | SdFat, JPEGDEC, AnimatedGIF, wolfSSL, Arduino BLE controller, Arduino ROM libc, pioarduino cache | Applied by scripts under `scripts/` |
| Host tests | GoogleTest **v1.17.0** (FetchContent) | |

**Fork changes since the import:** `872090de` turns off upstream OTA (empty release URL; the update check returns `NO_UPDATE`) and adds a CrossPoint credit to the README. `895f0337` adds the Flyleaf docs and rules. `7df196f0` removes upstream project files (governance, release workflows, issue templates, some agent skills). `4957e05a` fixes the CI cppcheck runner. Reader, HAL and SDK code are otherwise unchanged.

## 2. Toolchain and build

| Tool | Version |
|---|---|
| PlatformIO Core (repo `.venv`) | 6.1.19 |
| Nested core (`~/.platformio/penv`) | pioarduino 6.1.19 (**must be pinned manually**, see below) |
| Python (`.venv`) / system | 3.13.1 / 3.12.3 |
| Xtensa GCC | esp-14.2.0_20260121 (14.2.0) |
| esptool | 5.3.0 |
| CMake (host tests) | 4.3.3 |

**Reproducible build (Linux/WSL):**

```sh
git checkout 4cb86d09   # the evaluated revision; later commits change the sizes below
git submodule update --init --recursive
python3 -m venv .venv && . .venv/bin/activate
python -m pip install 'https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip'
pio pkg install -e sticky
~/.platformio/penv/bin/python -m ensurepip && ~/.platformio/penv/bin/python -m pip install 'pioarduino==6.1.19'   # required, see note
pio run -e sticky -t clean
pio run -e sticky
```

**Build result:** `pass`. After a clean (`.pio/build/sticky` removed), `pio run -e sticky` exited 0 in 45 s, using the custom core already built in this environment. The first build on a fresh toolchain took about 10 min because `firmware_tuned` rebuilds the Arduino core libraries.

**Issues found:**

1. **Nested core drift (fixed in the environment, not the repo).** On a fresh toolchain the `firmware_tuned` custom-core step upgraded the nested core to `pioarduino 6.2.0.post1`. The build then failed with `ModuleNotFoundError: No module named 'SCons.Tool.FortranCommon'`. Pinning it to 6.1.19, as getting-started and CI do, fixed it. The step is mandatory, not optional.
2. **`-t clean` fails on a fresh toolchain.** `scripts/patch_pioarduino_cache.py` expects `framework-arduinoespressif32-libs` to be installed already. Run `pio pkg install -e sticky` (or one build) first.

**CI:** `pass`. The `CI (build)` workflow (clang-format, cppcheck, `sticky` build) is green on `main` @ `4cb86d09`: [run 47269915183](https://github.com/Jonathan0823/flyleaf/actions/runs/47269915183).

## 3. Size and partitions

| Measure | Value |
|---|---|
| `firmware.bin` | **5,310,560 B** (5.06 MiB) |
| Flash (app image, PlatformIO) | 5,305,299 / 6,553,600 B = **81.0%** |
| Static RAM (`.dram0.data` + `.dram0.bss`) | 78,284 / 327,680 B = **23.9%** (data 30,188 B; bss 48,096 B) |
| IRAM text | 105,035 B |
| **App-slot headroom** | **1,243,040 B (1.19 MiB), 19.0%** of one OTA slot |

Partition table in use for `sticky`: `partitions.csv`

| Name | Type | Offset | Size |
|---|---|---|---|
| nvs | data/nvs | 0x9000 | 0x5000 (20 KiB) |
| otadata | data/ota | 0xE000 | 0x2000 (8 KiB) |
| app0 | app/ota_0 | 0x10000 | 0x640000 (6.25 MiB) |
| app1 | app/ota_1 | 0x650000 | 0x640000 (6.25 MiB) |
| spiffs | data/spiffs | 0xC90000 | 0x360000 (3.375 MiB). **Not mounted:** settings and state live on SD |
| coredump | data/coredump | 0xFF0000 | 0x10000 (64 KiB) |

The layout covers **16 MB**, and the build board is `esp32-s3-devkitc1-n16r8` (16 MB flash, 8 MB OPI PSRAM). The Sticky has **32 MB** flash, according to Seeed's official hardware repo (README, factory firmware manifests, `CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y` in their ESP-IDF examples). So the **top 16 MB is unused**. This is safe because the chip works fine addressed as 16 MB, and it is upstream CrossPoint's choice for every board. The build sets `board_build.flash_mode = dio` in `[base]`, and the image header confirms DIO at 80 MHz, matching Seeed's factory `--flash_mode dio --flash_freq 80m`. Only the size differs (16 MB vs 32 MB). Each custom feature has to fit in the ~1.19 MiB of app-slot headroom, and both OTA slots must hold the image. Using the extra 16 MB (bigger app slots or a data partition) would mean a custom board/partition change plus 32-bit flash addressing; defer until headroom actually runs short.

Largest static internal-RAM symbols (sticky ELF): `port_IntStack` 4,192 B, `g_cnxMgr` (Wi-Fi) 3,880 B, UI theme token pool 3,448 B, `BleKeyboardHost` instance 2,152 B, `fontCacheManager` 2,124 B, `s_coredump_stack` 1,892 B, `fontDecompressor` 1,504 B. No single symbol dominates.

## 4. Host regression baseline

| Suite | Result |
|---|---|
| CTest (`cmake -S test -B <dir>`, `ctest`): gtest suites plus 10 registered Python suites | **890 / 890 passed** (`pass`) |
| `test/test_patch_animatedgif.py` (not registered in CTest) | 3 tests OK (`pass`) |
| `test/test_text_settings_layout.py` (not registered in CTest) | passed (`pass`) |

There are no inherited failures. Two Python suites are not wired into CTest, so run them directly. `pytest` is not installed and is not needed.

## 5. Upstream rules and licenses

- Inherited agent rules (`.agents/rules/`) still apply where `AGENTS.md` doesn't override them. The main ones:
  - use the HAL (`HalStorage`/`HalFile`, `HalMemory`, …), never SDK classes directly
  - C++20, with no exceptions or RTTI
  - budget internal RAM and PSRAM separately, including `largestBlockBytes`
  - `HalMemory::allocatePsram()` returns null rather than falling back to internal RAM
  - every user-facing string goes through `tr(STR_*)` and `scripts/gen_i18n.py`
  - format with `./bin/clang-format-fix`
  - changes to input, display or layout are checked in all four orientations
- Architecture: one `ActivityManager` owns the render task and an activity stack. Activities implement `onEnter`/`onExit`/`loop`/`render` and are launched with `pushActivity`/`replaceActivity` or the `goTo…` helpers.
- Licenses: `pass`. The CrossPoint MIT `LICENSE` is kept, with its copyright line. The README credits upstream and states that firmware binaries include wolfSSL (GPLv3). The FreeInk SDK carries its own `LICENSE` and `NOTICE`. Vendored scripts keep `LICENSE-Apache-2.0`. CrossPoint 2.0.0 had no `licenses/` directory, so none was removed.

## 6. Backup, flash and recovery procedure (for #5)

**Never** relock USB, burn eFuses, or turn on secure boot or flash encryption. No step below needs any of these.

The Sticky's USB-C port goes through a WCH USB-UART bridge to UART0, so it shows up as `/dev/ttyUSB*` or `/dev/ttyACM*` on Linux. On WSL, attach it with `usbipd` first.

1. **Back up the SD card.** Copy the whole card, including the hidden `/.crosspoint/` folder (settings, progress, credentials), to the PC. Check that the copy opens.
2. **Back up the stock flash (before the first Flyleaf flash).**
   `pio pkg exec -p tool-esptoolpy -- esptool --chip esp32s3 -p <PORT> -b 921600 flash-id`, then
   `… read-flash 0x0 ALL sticky-stock-full.bin`. `flash-id` also reports the real flash size (16 MB or 32 MB). Keep this image: it is the last-resort restore.
3. **Flash Flyleaf:** `pio run -e sticky -t upload --upload-port <PORT>`. This writes the bootloader, partition table and app at their offsets.
4. **Recovery paths, mildest first:**
   - *Bad app image:* the bootloader falls back to the other OTA slot only if that slot holds a valid app (for example after an earlier OTA or SD update). Right after the first USB flash the other slot may be empty; then reflash over USB.
   - *Firmware boots but is broken:* hold **UP + POWER** at boot to open the built-in **SD firmware picker** (`SdFirmwareUpdateActivity`, recovery mode), then flash a known-good `.bin` from SD. Keep a known-good `firmware.bin` on the card.
   - *Won't boot far enough:* reflash over USB as in step 3. If auto-reset doesn't enter download mode, the BOOT/strap button method still has to be found on the hardware. GPIO0 is a strap pin and also the sensor I2C SCL.
   - *Restore stock:* `esptool … write-flash 0x0 sticky-stock-full.bin`.
5. Test at least one recovery path for real: SD picker, or reflash from download mode.

### Results (2026-12-04, owner device)

| Step | Status | Notes |
|---|---|---|
| SD card backup | n/a | Card was empty before the first flash (owner reports a "V3" card); nothing to back up |
| Stock flash backup | pass | `read-flash 0x0 ALL`, 33,554,432 bytes; boot image magic `0xE9` at 0x0, partition table magic `0xAA50` at 0x8000 (stock partitions: nvs, otadata, phy_init, app0, app1, sys_storage, usr_storage, coredump). Kept off-repo with a SHA-256 file. Not re-verified against the chip |
| Flash Flyleaf | pass | `pio run -e sticky -t upload`; boots to home, one EPUB read fine |
| Recovery: USB reflash | pass | Reflashed the same build over USB; booted back to the reader with no button presses |
| USB lock, fuses, secure boot | unchanged | No eFuse or security command was run |

**Deviations from the procedure above:**
- On WSL the port was `/dev/ttyACM0` (bridge VID:PID `1A86:55D3`, WCH), not `/dev/ttyUSB*`.
- Auto-reset enters download mode reliably (flash-id, read-flash, upload); no BOOT button needed so far.
- `read-flash` at 921600 baud failed at ~2.4% through usbipd; 460800 worked and took ~15 min (~300 kbit/s). The screen stays blank while the chip sits in download mode; that is expected.
- A fresh clone needs `git submodule update --init --recursive` before the first build, or PlatformIO fails with "Can not create a symbolic link for `freeink-sdk/libs/network/BleKeyboardHost`".

## 7. Hardware checklist (for #6)

Run on the unmodified `sticky` build. Rows marked `pass` come from owner reports or, for H21, a command run on the device.

| # | Check | Status | Notes |
|---|---|---|---|
| H1 | Boots to home; serial log readable at 115200 | pass | `[MEM]` lines every 10 s, internal and PSRAM separately |
| H2 | Representative EPUBs open and read offline (small, large, images, CJK/RTL if used) | pass | Owner: books read fine offline, more than 20 pages. Large and image-heavy books not singled out |
| H3 | Page turns (buttons, touch) | pass | Owner turned 20+ pages; which input (buttons or touch) not recorded |
| H4 | Library browse; recent books | pass | Owner: "all fine" (blanket report, no per-item notes) |
| H5 | Bookmarks save; resume position survives restart and sleep | pass | Owner: "all fine" (blanket report, no per-item notes) |
| H6 | Settings persist across restart | pass | Owner: "all fine" (blanket report, no per-item notes) |
| H7 | Touch (GT911) accuracy across the screen | pass | Owner: "all fine" (blanket report, no per-item notes) |
| H8 | Buttons: UP (GPIO5), DOWN (GPIO6), OK/POWER (GPIO4; click = confirm, hold = sleep) | pass | Owner: "all fine" (blanket report, no per-item notes) |
| H9 | Orientations: portrait, inverted, landscape CW, landscape CCW, and which way is "up" | pass | Owner: "all fine" (blanket report). SDK note: SDK ships `NO_FLIP`; mount orientation unvalidated |
| H10 | Sleep / wake (power button, timeout); lock screen | pass | Owner: "all fine" (blanket report, no per-item notes) |
| H11 | SD storage under load (open a large book, browse while reading) | pass | Owner: "all fine" (blanket report). SDK note: SD shares the display SPI bus; watch for glitches or corruption. If flaky, the SDK suggests 10 MHz |
| H12 | Highlights: create, reopen, view | pass | Owner: highlight / clip works |
| H13 | StarDict dictionary lookup | skipped | Owner skipped: no dictionary installed. The Look Up entry only appears once one is in `/dictionaries/` |
| H14 | Web file transfer over Wi-Fi | pass | Owner report |
| H15 | OPDS browse and download | skipped | Owner does not use OPDS |
| H16 | OTA: update check reports "no update" (disabled in fork) | pass | Owner confirmed. OTA stays off for now; updates go over USB or SD `firmware.bin` |
| H17 | Battery % / charging shown (BQ27220 gauge, charge status GPIO40) | pass | Owner: "all fine" (blanket report, no per-item notes) |
| H18 | IMU tilt page-turn (Settings → tilt) works; gesture direction correct | pass | Owner: tilt page-turn works on the Sticky (the user guide says X3-only; out of date for this board) |
| H19 | IMU readings plausible for future desk detection (D03) | deferred | Not reachable in the unmodified build. Owner deferred until D03 is planned; needs a standalone probe firmware |
| H20 | RTC keeps time across sleep and power-off; clock sync works | pass | Owner: clock works |
| H21 | `esptool flash-id` reports 32 MB | pass | Winbond (mfr `ef`, device `4019`), 32 MB, quad, 3.3 V. Chip ESP32-S3 (QFN56) rev v0.2, 8 MB embedded PSRAM. Build uses 16 MB, see §3 |

## 8. Peripherals (from code)

| Part | Access | State in firmware | Limits / notes |
|---|---|---|---|
| IMU LSM6DS3TR-C (I2C 0x6A, SDA1/SCL0) | SDK `Imu` → `HalTiltSensor` | **Used** for tilt page-turn (gyro flick ≥ 270 °/s, 20 Hz poll) | SDK `Imu::read` gives accelerometer + gyro, but nothing reads orientation or placement yet. D03 would need new code |
| RTC PCF8563 (0x51, same bus) | SDK `Rtc` → `HalClock` | **Used**: status-bar clock, clock settings, network time sync | Stores UTC; POSIX TZ applied; read cached ~10 s |
| Buzzer (GPIO48, LEDC) | SDK `Buzzer` (`tone`, `beep`, `noTone`) | **Not linked** (not in `lib_deps`) | `tone(f, ms)` with a duration **blocks**; use a continuous tone plus `noTone()` from a timer for P05 and P11 |
| PDM mic MSM261DDB020 (CLK19, DATA20, EN38) | SDK `Microphone` (`FREEINK_CAP_MIC`) | **Not linked** | Pins come from the schematic only; no vendor demo uses them, so they're unconfirmed |
| SHT40 temp/humidity (0x44) | SDK `EnvironmentSensor` | Not linked | Not needed on the roadmap |
| Fuel gauge BQ27220 (0x55) | `BatteryMonitor` | Used | |
| Haptics | n/a | Sticky has no motor | |

## 9. Baseline scenario (for #6)

Build: unmodified `sticky` (`LOG_LEVEL=2`). Monitor: `python3 scripts/debugging_monitor.py` (or `pio device monitor -b 115200`), saving the log to a file. **Don't** paste logs that show Wi-Fi passwords, OPDS tokens or other credentials.

**Existing instrumentation, nothing added:**
- Every 10 s the main loop logs `[MEM] Free/Total/Min Free/MaxAlloc` for **internal** RAM and, separately, for **PSRAM** (`BOARD_HAS_PSRAM` is set for this board).
- The reader logs `ERS` lines: `Rendered page in …ms` and `Page render: prewarm/bw_render/display/total …ms`.

**Scenario (same every time):**
1. Charge to 100%. Cold boot, then wait 30 s on home. Record a MEM sample.
2. Open the same reference EPUB at the same location. Turn 20 pages forward with the button. Record MEM after pages 1, 10 and 20, plus every `Page render` total.
3. Open a dictionary lookup, then close it. Record MEM.
4. Go back to home, then open the same book again (resume). Record MEM, to look for leaks.
5. Sleep for 10 min, then wake. Check that the position is kept. Record MEM.
6. **Power:** record battery % at the start and end of a fixed reading session (for example 60 min, one page turn per minute, Wi-Fi off). Also record overnight standby drain over 8 h of sleep. If you have a USB power meter, add current draw for idle, page turn and sleep.

| Measure | Value | Status |
|---|---|---|
| Internal heap free / largest block at home | 218,656 B / 155,636 B (idle, ~20 s after boot) | pass |
| Internal heap free / largest block after 20 pages | 208,536 B / 155,636 B | pass |
| PSRAM free / largest block after 20 pages | 8,331,160 B / 8,257,524 B | pass |
| Min-free (internal) over the scenario | 201,304 B (after reopening the book) | pass |
| Heap change after reopening the book (leak check) | Internal 208,536 → 208,540 B at the same page: no leak. PSRAM 8,331,160 → 8,307,728 B (−23 KB, one sample; likely the cached image payload) | pass |
| Page render total: median / max | Text pages: 988.5 ms / 998 ms (12 pages logged, pages 9–20). Page with a 372×245 JPEG: 2,132 ms first view (decode + cache), 2,318 ms on reopen | pass |
| Battery drain per reading hour | ~4 %/h on 0.1.0-rc5 (see §13) | measured in Phase 1 |
| Standby drain per 8 h | ~0 % overnight on 0.1.0-rc5 (see §13) | measured in Phase 1 |

Scenario run on 2026-12-04 with "Atomic Habits" (EPUB): 20+ pages forward with the button, then home and reopen at the same page. The log covers pages 9–21; the dictionary step (3) was skipped (no dictionary installed), and sleep/wake (5) was checked separately under H5/H10. Each text page turn takes ~1 s, about half of it `wait` in the grayscale (anti-aliased) refresh; a UX observation, not a failure. Power is deferred: measure it before the first feature that changes power behaviour (Pomodoro, sync).

Early sample, not the scenario above: idle at home ~50 s after boot, internal free 215,776 / total 294,108 B, min free 187,956 B, largest block 155,636 B; PSRAM free 8,335,032 / 8,388,608 B, largest block 8,257,524 B. A second boot logged internal free 218,656 B, min free 210,108 B, largest block 155,636 B; PSRAM free 8,320,180 B (~67 KB used), largest block 8,257,524 B, steady across 20–50 s.

PSRAM "Min Free" logs `0` even though nearly all PSRAM is free, so that field looks unreliable for PSRAM; use free and largest block instead. See §11.

## 10. Path to a standalone activity (Phase 1 Pomodoro)

- Add an `Activity` subclass in its own folder (for example `src/activities/focus/`) with `onEnter` (allocate once, PSRAM for anything big), `loop` (input via `MappedInputManager`), `render(RenderLock&&)` and `onExit` (free everything).
- Open it with `activityManager.pushActivity(...)` so Back returns to home. Add a home entry next to `HomeMenuItem` and the `HomeActivity` menu list. Put user-facing strings in `english.yaml` and regenerate i18n.
- Timing: use `millis()`/`HalClock`, not blocking waits. Override `preventAutoSleep()` only while a session runs. The buzzer needs the SDK `Buzzer` lib added to `lib_deps` (and probably a small HAL wrapper, to follow the HAL rule). Keep the reader edits at zero.
- Whether a timer can survive deep sleep (RTC alarm or timer wake) is **unknown**. Per the roadmap, document the limitation rather than polling.

## 11. Failures, unknowns and open questions

- The nested-core drift and `-t clean` problems on a fresh toolchain (§2). Worth a short note in the README build section.
- Flash: 32 MB part used as 16 MB (by design for now) (H21).
- Unvalidated SDK items: panel orientation (H9), SD/display bus sharing (H11), mic pins, IMU raw readings (H19).
- Deferred by the owner until a feature needs them: buzzer (P05/P11), microphone (P01) and raw IMU readings (D03). None is linked in the unmodified build; test each with a standalone probe firmware when its feature is planned.
- How to enter download mode by hand on the Sticky, if auto-reset ever fails (it has worked every time so far, §6).
- Whether a timer or alarm can wake the device from deep sleep (matters for P05/P11).
- PSRAM `Min Free` (`heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM)`) is already `0` at the first `[MEM]` sample (~20 s after boot) while ~8.3 MB is free. A search of `src/`, `lib/` and the SDK found no boot-time allocation that fills PSRAM, so the cause is probably below the firmware (Arduino/ESP-IDF startup). Unproven; harmless for now.
- `sticky` builds use `-DCROSSPOINT_WAIT_FOR_USB_SERIAL` (a 250 ms boot delay) and `LOG_LEVEL=2`. Measure power on the same build for every baseline, or note the difference when measuring a release-style build.

## 12. Exit gate

| Roadmap criterion | Evidence | Status |
|---|---|---|
| Reproducible build | §2 clean build + green CI on main | pass (desk) |
| Recorded partition headroom | §3: 1.19 MiB / 19.0% per OTA slot | pass (desk) |
| Clear route to an independent activity | §10 | pass (desk) |
| Verified device recovery | §6, #5 | pass (USB reflash) |
| Usable offline reader | §7 H1–H16, #6 | pass (H13, H15 skipped) |
| Recorded baseline (memory, page turn, power) | §9, #6 | pass (memory, page turn); power deferred to Phase 1 |
| Owner confirmation | — | pass (2026-12-04) |

## 13. Phase 1 gate (v0.1, #14)

Build: `0.1.0-rc5` (`d6ba0c0`), `sticky` env. Results reported by the owner on 2026-12-06.

**Power method:** the battery % shown on the status bar at the start and end of each run, unplugged (USB would charge the battery), with Wi-Fi and BLE off. The % comes from battery voltage and moves in 1 % steps, so short runs are coarse.

**Baseline decision:** Pomodoro (#12) landed before a power baseline was taken, so these rc5 runs are the baseline. Drain is low enough that the owner chose not to re-measure the Phase 0 build for a before/after comparison.

| Measure | Result | Status |
|---|---|---|
| Standby drain, overnight sleep | ~0 % | pass |
| Reading drain | ~2 % over 30 min with frequent page turns (~4 %/h) | pass |
| Idle on Home until auto-sleep | ~0 %; auto-sleep triggered | pass |
| Sleep/wake cycles | 20 of 20, no failures | pass |
| Reader regression (open, page turn, resume, bookmarks) | Owner: OK | pass |
| Pomodoro device checks (#27) | Owner: full cycle, cue while reading, auto-sleep rules, sleep and restart mid-phase, both modes all pass. Finding: the phase-end cue (two 120 ms beeps / one 500 ms beep) is too short to notice; known limitation for v0.1, longer cue planned for v0.1.1 | pass |
| Heap/PSRAM with Pomodoro open and closed (#27) | Internal free 204,548 B, largest block 155,636 B, min free 201,396 B; PSRAM free 8,279,656 B, largest block 8,257,524 B. Identical with the timer running and not, so no leak. Against the Phase 0 Home baseline (218,656 B free) the rc5 firmware uses ~14 KB more internal RAM; the largest block is unchanged | pass |

**Not measured, waived by the owner:** desk-mode battery drain (same panel and SoC as handheld), heap after 20 pages in both modes, and battery drain of a Pomodoro spanning sleep (#27 checked that it works across sleep; deep sleep drain is ~0 %).

| Roadmap criterion | Evidence | Status |
|---|---|---|
| Independently usable e-reader | Reader regression above | pass |
| Working Pomodoro | #27 | pass (short cue is a known limitation) |
| Fixed artwork | #11 | pass |
| Manual desk/handheld switch that does not interrupt books | #13 | pass |
| Reliable sleep/wake | 20/20 cycles above | pass |
| Compared against baseline | Power table above | pass |
| Tag v0.1 | `v0.1.0` | pending (after this lands on main) |

## 14. Highlights and dictionary hardware check (R03, R04, #62)

Build: `0.3.0-rc5`, `sticky-gh_release` env. Results reported by the owner on 2026-12-08.

| Check | Result | Status |
|---|---|---|
| R03: make a highlight (Clip), close and reopen the book | Owner: still highlighted | pass |
| R03: add a note to a highlight | Not a feature: a clipping is the highlighted text only, with no note field. The check assumed one; adding notes would be new work | n/a |
| R04: look up a word in an installed StarDict dictionary | Owner: works | pass |
| R04: no dictionary installed | Fails gracefully: the Look Up entry only appears once a dictionary is in `/dictionaries/` (see H13) | pass |

No fixes were needed on the Sticky.
