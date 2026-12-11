<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/banner-dark.svg">
    <img alt="Flyleaf: personal firmware for the reTerminal Sticky" src="docs/images/banner-light.svg" width="100%">
  </picture>
</p>

# Flyleaf

Flyleaf is e-reader firmware for the **Seeed reTerminal Sticky**. It keeps the CrossPoint reader and adds a focus timer, tasks, habits and reading stats.

<table>
  <tr>
    <td align="center"><img src="docs/images/screenshots/home.png" width="240" alt="Home screen with the clock, Continue Reading, the Pomodoro card and app tiles"><br><sub>Home</sub></td>
    <td align="center"><img src="docs/images/screenshots/today.png" width="240" alt="Today planner with Habits, week dots and streaks, then Overdue and Today Tasks"><br><sub>Today: Habits and Tasks</sub></td>
    <td align="center"><img src="docs/images/screenshots/habit-calendar.png" width="240" alt="Habit calendar with streak, best streak and ticked days for the month"><br><sub>Habit calendar</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/screenshots/reader.png" width="240" alt="An EPUB page in the reader"><br><sub>Reader</sub></td>
    <td align="center"><img src="docs/images/screenshots/pomodoro.png" width="240" alt="Pomodoro focus timer dial"><br><sub>Pomodoro</sub></td>
    <td align="center"><img src="docs/images/screenshots/expenses.png" width="240" alt="Expenses month calendar with daily totals and the Day's entries"><br><sub>Expenses</sub></td>
  </tr>
  <tr>
    <td align="center" colspan="3"><img src="docs/images/screenshots/desk-home.png" width="480" alt="Desk Home in landscape: large clock, Pomodoro and Today's Tasks"><br><sub>Desk Home (landscape)</sub></td>
  </tr>
</table>

<sub>Screenshots from the desktop simulator with sample data.</sub>

## What it adds

- **Pomodoro focus timer** with a phase-end sound. It keeps running while you read.
- **Today planner** with Habits (week dots, streaks, a calendar per Habit) and Tasks (Overdue, Today, Done), managed on the device or in the web page.
- **Expenses**: a month calendar of daily spending with a summary by category.
- **Reading stats** kept on the SD card.
- **Desk and handheld Home screens**, switched by hand.
- **Lock-screen artwork** and sleep-screen orientation for lanyard use.

See the [release notes](docs/releases/) for what changed in each version.

## Install

Download `flyleaf-X.Y.Z-sticky.bin` from the [Releases](https://github.com/Jonathan0823/flyleaf/releases) page, then use one of these:

- **SD card:** copy the file to the card, then open **Settings → System → SD Card Firmware Update**.
- **USB:** flash it from a PC. See [releasing and updating](docs/releasing-and-updating.md) for the command.

The first Flyleaf release must be installed by SD card or USB. After that, the Wi-Fi updater can install newer releases.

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

Toolchain setup is in [getting started](docs/contributing/getting-started.md).

## Credits

Flyleaf is based on [CrossPoint Reader 2.0.0](https://github.com/crosspoint-reader/crosspoint-reader/tree/2.0.0). Thanks to the CrossPoint contributors. Flyleaf is independent and is not affiliated with or endorsed by CrossPoint.

## License

The original CrossPoint copyright and MIT license are in [LICENSE](LICENSE).
Third-party code keeps its own licenses. Firmware binaries include wolfSSL and
are distributed under GPLv3.
