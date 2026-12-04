# Flyleaf agent guide

Personal, reading-first firmware for the Seeed reTerminal Sticky, based on
CrossPoint Reader. This file overrides conflicting rules in `.agents/`.

- **Plan:** read [vision](planning/VISION.md) and [roadmap](planning/ROADMAP.md). Work only on the
  active milestone (Phase 0); the owner confirms exit gates.
- **Design:** reading and the offline core come first. Reuse CrossPoint and
  FreeInk SDK features, isolate custom code and keep reader edits small.
- **Code:** check the relevant `.agents/rules/` file. Put large buffers in PSRAM,
  handle allocation failure and never run Wi-Fi and BLE together.
- **Verify:** for firmware changes, run relevant tests, `./bin/clang-format-fix -g`
  and `pio run -e sticky`. Report size, skipped checks and hardware checks the
  owner must do. Never claim hardware results.
- **Git:** commit, push, publish or flash only when the owner asks. Branch from
  `main`. Use `<type>: <summary>` commits. Preserve license notices.
- **Privacy:** never log or commit credentials, OTPs or private transaction data.
