# Desktop simulator

Run Flyleaf in a desktop window on Linux or WSL, without flashing the Sticky. It uses the official
[CrossPoint simulator](https://github.com/crosspoint-reader/crosspoint-simulator) with its Sticky
profile (800x480, touch and swipe, RTC, tilt). Use it to check UI layouts, especially the desk-mode
landscape screens. It is a developer tool: it is not built by CI and does not touch the device
(`sticky`) build.

## Prerequisites

```sh
sudo apt install libsdl2-dev libssl-dev
```

`curl` must also be installed. On WSL, a graphical session is needed (WSLg on Windows 11 works).

## Build and run

```sh
pio run -e simulator_sticky -t run_simulator
```

The first build downloads the simulator and compiles the firmware for the host; later builds are
incremental. The binary is `.pio/build/simulator_sticky/program`.

Put EPUBs in `./fs_/books/` (this stands in for the SD card; `fs_` is git-ignored). Keys: Up/Down
page buttons, Left/Right front buttons, Return confirm, Escape back, P power, S sleep; the mouse
taps and swipes. After layout changes, back up each book's `progress.bin` and clear only the affected book's
`./fs_/.crosspoint/epub_*/sections/` directory; the book directory also holds its reading position. Keep the
settings files (`settings.json`, `focus.bin`, `pomodoro.bin`, `device_mode.bin`).

For scripted screenshots set `CROSSPOINT_SIM_INPUT_SCRIPT`, `CROSSPOINT_SIM_SCREENSHOTS` and
`CROSSPOINT_SIM_WINDOW_SCALE`; see the simulator README for the full list.

## How it is wired

- `[env:simulator]` and `[env:simulator_sticky]` in `platformio.ini`. The simulator is pinned to
  commit `20ded4de6e6573f03b53f60b88e08b4c1059ce4d`, the newest one dated before the CrossPoint
  import (2.0.0). Bump the pin deliberately and re-check the stand-ins below.
- The simulator replaces `lib/hal` wholesale (`lib_ignore = hal`). Flyleaf-only HAL additions get
  stand-ins in `simulator/`, which only the simulator envs compile:
  - `HalBuzzer` and the `cue` pattern headers: a no-op that logs the cue.
  - `HalClock::formatEpoch`: the simulator's `HalClock` lacks it, so `PomodoroActivity.cpp` calls
    `simflyleaf::formatEpoch` under `#ifdef SIMULATOR`.
  - `HalDisplay::getControllerName`: the simulator's `HalDisplay` lacks it, so `AboutActivity.cpp`
    shows the board profile's controller under `#ifdef SIMULATOR`.
- `simulator_sticky` sets `BOARD_HAS_PSRAM` (the Sticky has 8 MB). Without it the simulator reports no PSRAM
  and the Flyleaf and Cover Grid home themes fall back to Lyra.
- OTA, firmware flashing and the S3 platform files are excluded, as in the simulator sample; the
  simulator stubs the update path.

## Disk cost and removal

About 0.5 to 0.7 GB: `libsdl2-dev` is about 220 MB, plus the simulator checkout and build output.

```sh
rm -rf .pio/build/simulator_sticky .pio/libdeps/simulator_sticky   # build output and simulator checkout
rm -rf fs_                                                          # simulated SD card
sudo apt remove libsdl2-dev && sudo apt autoremove                  # SDL2 (libssl-dev is often needed elsewhere)
```

## Known limits

- No e-ink behaviour: no ghosting, refresh timing, waveforms or partial-refresh artefacts.
- No power behaviour: sleep is simulated by relaunching the process; no battery or brownout.
- No buzzer, haptics, BLE page turner or real Wi-Fi; networking goes through the host.
- Image decoding is a rough grayscale preview; protected-book crypto returns errors.
- Memory and PSRAM limits are not modelled; check heap on the device.
- New HAL methods in Flyleaf need a stand-in here, or the simulator build fails to link.
