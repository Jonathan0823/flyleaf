<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/banner-dark.svg">
    <img alt="Flyleaf: personal firmware for the reTerminal Sticky" src="docs/images/banner-light.svg" width="100%">
  </picture>
</p>

<p align="center">
  <b>A reading-first desk companion for the Seeed reTerminal Sticky.</b><br>
  Read, focus and plan your day on one e-ink screen, all offline.
</p>

<p align="center">
  <a href="https://github.com/Jonathan0823/flyleaf/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Jonathan0823/flyleaf?label=release"></a>
  <a href="https://github.com/Jonathan0823/flyleaf/actions/workflows/ci.yml"><img alt="CI" src="https://img.shields.io/github/actions/workflow/status/Jonathan0823/flyleaf/ci.yml?branch=main&label=CI"></a>
  <img alt="Device: reTerminal Sticky" src="https://img.shields.io/badge/device-reTerminal%20Sticky-555">
  <a href="https://www.seeedstudio.com/sticky/playground/flyleaf/"><img alt="Listed on Sticky Playground" src="https://img.shields.io/badge/Sticky%20Playground-listed-brightgreen"></a>
</p>

<p align="center">
  <a href="https://github.com/Jonathan0823/flyleaf/releases/latest">Download</a> •
  <a href="#install">Install</a> •
  <a href="docs/releases/">Release notes</a> •
  <a href="#build-from-source">Build</a>
</p>

<p align="center">
  <img src="docs/images/photos/desk-home.jpg" width="62%" alt="Flyleaf on a reTerminal Sticky in landscape on a desk, showing the desk Home">
  <img src="docs/images/photos/home.jpg" width="35%" alt="Flyleaf on a reTerminal Sticky in portrait on its stand, showing the handheld Home">
</p>

<p align="center">
  <img src="docs/images/screenshots/home.png" width="240" alt="Home screen with the clock, Continue Reading, the Pomodoro card and app tiles">
  <img src="docs/images/screenshots/today.png" width="240" alt="Today planner with Habits, each with a week of dots and a streak, then an overdue Task">
  <img src="docs/images/screenshots/pomodoro.png" width="240" alt="Pomodoro focus timer with 20 minutes left">
</p>

## Why Flyleaf

The reTerminal Sticky is a good e-reader that spends most of its day sitting on a desk. Flyleaf keeps the full
[CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) reader and makes the rest of that day useful: a
focus timer, a daily planner, habits and a spending log, all on the same calm screen.

- **Reading comes first.** Nothing gets between you and your book. The extras live around the reader, not in it.
- **Offline by design.** Everything works without Wi-Fi or an account. Your data is plain files on the SD card.
- **Text at your size.** Menus use Noto Sans, the reader's default font, and **Settings → Display → Interface Text
  Size** makes them Small, Normal or Large. The book's text size is a separate setting.
- **Phone when you want it.** Turn on Wi-Fi and manage Tasks, Habits and Expenses from a browser.

## Features

<table>
  <tr>
    <td width="55%">
      <h3>📖 Read</h3>
      Everything the CrossPoint reader does: EPUB with hyphenation, footnotes, custom fonts, dictionaries, highlights
      and OTA updates. Flyleaf adds <b>reading stats</b>, so you can see how much you read today and this week.
    </td>
    <td align="center">
      <img src="docs/images/screenshots/reader.png" width="160" alt="An EPUB page in the reader">
      <img src="docs/images/screenshots/reading-stats.png" width="160" alt="Reading stats: time and pages for today and this week">
    </td>
  </tr>
  <tr>
    <td>
      <h3>⏱ Focus</h3>
      A <b>Pomodoro timer</b> with work and break phases and a sound when each phase ends. It keeps running while you
      read, and its card on Home shows the time left at a glance.
    </td>
    <td align="center"><img src="docs/images/screenshots/pomodoro.png" width="220" alt="Pomodoro focus timer with 20 minutes left"></td>
  </tr>
  <tr>
    <td>
      <h3>✅ Plan</h3>
      The <b>Today planner</b> puts the day on one page. Habits come first, with tick boxes, a week of dots and a
      streak. Tasks follow, grouped as Overdue, Today and Done, and they can repeat. Each Habit has its own calendar
      with its current and best streak.
    </td>
    <td align="center">
      <img src="docs/images/screenshots/today.png" width="160" alt="Today planner with Habits and Tasks">
      <img src="docs/images/screenshots/habit-calendar.png" width="160" alt="Habit calendar with streak, best streak and ticked days">
    </td>
  </tr>
  <tr>
    <td>
      <h3>💸 Track</h3>
      <b>Expenses</b> in a month calendar: each day shows what you spent, shaded by how much. Add an entry in a few
      taps, then open the summary to see the month by category.
    </td>
    <td align="center"><img src="docs/images/screenshots/expenses.png" width="220" alt="Expenses month calendar with daily totals"></td>
  </tr>
  <tr>
    <td>
      <h3>🖥 On the desk or in your hand</h3>
      A <b>desk Home</b> in landscape with a large clock, the timer and today's Tasks, and a <b>handheld Home</b> in
      portrait. Switch between them by hand. For lanyard use there is lock-screen artwork and a sleep-screen
      orientation setting.
    </td>
    <td align="center"><img src="docs/images/screenshots/desk-home.png" width="300" alt="Desk Home in landscape: large clock, Pomodoro and Today's Tasks"></td>
  </tr>
  <tr>
    <td>
      <h3>🌐 From your phone</h3>
      Connect to Wi-Fi and open the device's web page (it has no login, so use a network you trust; the device hotspot is open, so use it only when you control who can connect). Tick Habits, add and edit Tasks, log Expenses and see the
      month's spending by category and by day. The same page also handles files, fonts, artwork and settings.
    </td>
    <td align="center">
      <img src="docs/images/screenshots/web-tasks.png" width="160" alt="Web Tasks and Habits page on a phone">
      <img src="docs/images/screenshots/web-expenses.png" width="160" alt="Web Expenses page on a phone">
    </td>
  </tr>
</table>

<sub>The two photos at the top show the real device. Screenshots are from the desktop simulator and a local preview of the web page, with sample data.</sub>

## Flyleaf and CrossPoint

Flyleaf is built on CrossPoint Reader 2.0.0 for one device, the reTerminal Sticky.

| | CrossPoint | Flyleaf |
|---|:---:|:---:|
| EPUB reader, fonts, dictionaries, highlights | ✓ | ✓ |
| Web file transfer, settings and OTA updates | ✓ | ✓ |
| Pomodoro focus timer | | ✓ |
| Today planner with Tasks and Habits | | ✓ |
| Expenses | | ✓ |
| Reading stats | | ✓ |
| Desk and handheld Home screens | | ✓ |
| Devices | many | reTerminal Sticky |

If you have a different device, use CrossPoint.

## Install

Use one of these. For SD card or USB, first download `flyleaf-X.Y.Z-sticky.bin` from the
[Releases](https://github.com/Jonathan0823/flyleaf/releases) page.

- **Browser:** no download needed. Open [Flyleaf on Sticky Playground](https://www.seeedstudio.com/sticky/playground/flyleaf/)
  in desktop Chrome or Edge, connect the Sticky with a USB data cable and click **Connect & flash**. If you are replacing
  another firmware, use the erase option (**Erase flash + flash**).
- **SD card:** copy the file to the card, then open **Settings → System → SD Card Firmware Update**.
- **USB:** flash it from a PC. See [releasing and updating](docs/releasing-and-updating.md) for the command.

Your first Flyleaf install must be from the browser, by SD card or by USB. After that, the Wi-Fi updater can install newer releases.

## Update

- **Wi-Fi:** **Settings → System → Check for updates**. It offers the newest stable release.
- **Pre-releases:** turn on **Settings → System → Include pre-releases** to get release candidates over Wi-Fi.
- **SD card:** works for any version, including older ones.

Full details are in [releasing and updating](docs/releasing-and-updating.md).

## Build from source

```sh
git submodule update --init --recursive
pio run -e sticky
```

Toolchain setup is in [getting started](docs/contributing/getting-started.md). To try the UI without a device, run the
[desktop simulator](docs/simulator.md).

## Credits

Flyleaf is based on [CrossPoint Reader 2.0.0](https://github.com/crosspoint-reader/crosspoint-reader/tree/2.0.0). Thanks to the CrossPoint contributors. Flyleaf is independent and is not affiliated with or endorsed by CrossPoint.

## License

The original CrossPoint copyright and MIT license are in [LICENSE](LICENSE).
Third-party code keeps its own licenses. Firmware binaries include wolfSSL and
are distributed under GPLv3.
