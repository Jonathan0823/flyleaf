# Flyleaf

Personal, reading-first firmware for the Seeed reTerminal Sticky.

Based on [CrossPoint Reader 2.0.0](https://github.com/crosspoint-reader/crosspoint-reader/tree/2.0.0)
(`42d58daaabcf469a2e5e1ba871714fb9dcf51d29`). Thanks to the CrossPoint contributors.
Flyleaf is independent and is not affiliated with or endorsed by CrossPoint.

- Plans: [vision](planning/VISION.md), [roadmap](planning/ROADMAP.md)
- Inherited docs: [user guide](USER_GUIDE.md), [contributing](docs/contributing/README.md)

## Build

Install the toolchain from [getting started](docs/contributing/getting-started.md), then:

```sh
git submodule update --init --recursive
pio run -e sticky
```

## License

The original CrossPoint copyright and MIT license are in [LICENSE](LICENSE).
Third-party code keeps its own licenses. Firmware binaries include wolfSSL and
are distributed under GPLv3.
