- **Design:** reading and the offline core come first. Reuse CrossPoint and
  FreeInk SDK features, isolate custom code and keep reader edits small.
- **Code:** check the relevant `.agents/rules/` file. Put large buffers in PSRAM,
  handle allocation failure and never run Wi-Fi and BLE together.

## Agent skills

### Issue tracker

GitHub Issues on `Jonathan0823/flyleaf` (never upstream CrossPoint). See `docs/agents/issue-tracker.md`.

### Triage labels

Default vocabulary: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: root `GLOSSARY.md` + `docs/adr/`. See `docs/agents/domain.md`.
