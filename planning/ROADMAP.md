# Flyleaf — Development roadmap

Revision: 0.2 | 2026-12-03  
Product scope: 45 owner-selected features (35 from rev 0.1 plus 10 added in rev 0.2). Sequence: proposed working plan based on the agreed fork-first direction, not a calendar commitment. No implementation has been verified or completed by this document.

Changes since 0.1: Phase 1 slimmed (manual mode switch and a simple desk screen; automatic landscape deferred until the IMU is tested); on-SD record format moved to Phase 2; automatic expenses moved to a new Phase 3 right after v0.2; brain dump with AI organization is the headline of Phase 4; explain text, newspaper and agent status moved to the final optional phase; new daily-loop features; working agreements added. Phases 3–7 are renumbered.

Read [VISION.md](VISION.md) and [AGENTS.md](../AGENTS.md) first. Only work on the authorized milestone. Priorities: P0 foundation/reliability; P1 everyday value; P2 connected/advanced; P3 later enhancements. Priority is not permission to skip dependencies.

## Working agreements

- **No PRD.** VISION.md and this roadmap are the planning documents. Record technical decisions as short ADRs in `planning/decisions/` (one file per decision: context, decision, consequences) when a phase needs them, not up front.
- **One active milestone at a time.** Finish or explicitly park it before starting the next.
- **Timeboxes, not dates.** At 7–10 h/week: Phase 0 about 2–3 weeks; each later milestone about 4–8 weeks. If a timebox runs out, cut scope rather than extend indefinitely.
- **Tag a release per milestone** (v0.1, v0.2, …) once its exit gate passes, so there is always a known-good firmware to flash back to.

## Feature register (complete long-term scope)

IDs are local tracking identifiers, not external issue tickets. The phase column identifies the primary delivery milestone; later enhancements may extend earlier work. Reuse means inspect and validate the pinned CrossPoint version first, not assume a feature works on Sticky. Rows marked *new* were added in rev 0.2.

| ID | Selected feature | Priority | Phase | Delivery / acceptance |
|---|---|---|---|---|
| R01 | EPUB reader | P0 | 0 | Reuse; open and read representative EPUBs offline; page turns and resume remain reliable. |
| R02 | Offline library and bookmarks | P0 | 0 | Reuse; browse local books, save bookmarks and restore position after restart. |
| R03 | Highlights and annotations | P1 | 2 | CrossPoint already has highlights: verify on Sticky; save/reopen selected passages and annotations; add missing behavior only. |
| R04 | Dictionary and translation | P1 | 2 | Verify inherited StarDict offline lookup; connected translation is a late extra (phase 7); offline failure is graceful. |
| R05 | AI reading assistant | P3 | 7 | Explain selected text or summarize with configured external provider; reader unaffected when unavailable. |
| R06 | Reading statistics | P1 | 2 | Record reading sessions, progress and completed books without counting idle time as reading. |
| R07 | Knowledge rediscovery | P3 | 6 | Resurface saved highlights/ideas on demand or in review, without interrupting reading or changing locked artwork. |
| R08 | Personal newspaper | P3 | 7 | Finite, sourced reading edition delivered to library; offline reading; no infinite feed. |
| R09 | Send highlight to brain dump *(new)* | P2 | 4 | From a highlight, add the passage plus book/location to the capture inbox in one action; reading position unchanged. |
| P01 | Universal voice and text capture (brain dump) | P1 | 4 | Save free text or audio offline from a quick shortcut; text plus saved audio first, transcription later; preserve original until confirmed. |
| P02 | Personal to-do list | P1 | 2 | Small personal list (project work stays in Jira): add, complete, edit and persist tasks locally; simple Today view. One item type with P03 and P04 (optional repeat rule); add/edit from a phone browser via the web server, tick on device. |
| P03 | Recurring tasks | P1 | 2 | Generate due items using owner-defined schedules; no duplicates on restart. |
| P04 | Habit tracker | P1 | 2 | Configure and complete habits locally; reading/exercise/expenses supported; no automatic obligations. |
| P05 | Pomodoro timer | P1 | 1 | First custom feature; start/pause/stop, work/break durations, buzzer completion cue; preserve timing across navigation/sleep as supported. |
| P06 | Distraction parking lot | P1 | 4 | Capture an unrelated thought into the brain dump during focus and return to the session without losing the timer. |
| P07 | Daily and weekly review | P3 | 6 | Summarize actual recorded reading, focus, habits, tasks, expenses and ideas; optional reflection. |
| P08 | Focus session tied to intent *(new)* | P1 | 2 | Optional: Start stays one tap; the owner may pick an item from Today (no typing gate). On finish, log the outcome (done / partly / not) with the session. Voice intents wait for P01. |
| P09 | Shutdown ritual *(new)* | P1 | 3 | End-of-day flow of about 2 minutes: tick habits, confirm expenses, (from phase 4) review the brain dump inbox; triggers a batch sync when a companion is reachable. |
| P10 | Automatic habit ticks *(new)* | P1 | 2 | A reading session or completed focus session can tick its linked habit; owner can undo; thresholds configurable. |
| P11 | Buzzer nudges *(new)* | P1 | 2 | Short buzzer patterns for timers, reminders and habits instead of screen takeover; quiet hours and off switch; respects reading. |
| P12 | Brain dump organization *(new)* | P1 | 4 | Captured items are sorted (rules first, optional AI via PC/provider) into tasks, ideas, expenses and reminders as suggestions; nothing is filed until the owner confirms. |
| F01 | Automatic expense detection from Android | P1 | 3 | Extract eligible transactions from allowlisted bank notifications on the phone; phone keeps its own queue so dismissed notifications are not lost; unsupported/uncertain formats go to review. |
| F02 | Manual expense recording | P1 | 2 | Enter amount/category offline, edit corrections, persist record; minimize input steps. |
| F03 | Expense categorization | P1 | 3 | Rule-based suggestions and user correction in the expense inbox; basic manual category selection in phase 2. |
| F04 | Budget tracking | P2 | 5 | Set budgets and view spending against them, excluding non-expense transfers. |
| F05 | Transaction reconciliation | P2 | 5 | Detect duplicates and reconcile manual/automatic entries, distinguish refunds, transfers, top-ups and failures. |
| F06 | CSV export | P1 | 3 | Export complete expense records in a portable, documented format; verify amounts, dates and categories. Extend to other records later. |
| F07 | Expense inbox on Sticky *(new)* | P1 | 3 | Synced transactions arrive as pending items; one-tap confirm, or quick fix of amount/category/note; confirmed state syncs back. |
| C01 | Android companion application | P1 | 3 | Phase 3: minimal app for notification capture, local queue and idempotent batch sync to Sticky. Phase 5: pairing/management, calendar and filtered notifications. |
| C02 | PC web dashboard | P1 | 4 | Manage brain dump, tasks, habits, expenses, books, artwork and settings on PC. |
| C03 | Calendar synchronization | P1 | 5 | Sync selected events/reminders; cache next events; indicate stale data when offline. |
| C04 | Filtered phone notifications | P2 | 5 | Allowlist sources; important events may show small indicator; block distracting apps; no full-screen reader interruption. |
| C05 | AI agent results and status | P3 | 7 | Receive authenticated status/results and read reports; no remote execution, task initiation or approval. |
| C06 | Configurable AI provider | P2 | 4 | Owner selects known local/cloud provider for brain dump organization and can disable AI; core functions remain usable. |
| C07 | Offline synchronization queue | P0 | 3 | Persist pending records; retry safely with stable IDs, acknowledgment and deduplication (idempotent sync). |
| C08 | Jira items on Sticky (optional) *(new)* | P3 | 7 | Read-only display of a few selected Jira items on the desk screen; no editing; only if still wanted. |
| D01 | Static personalized lock screen | P0 | 1 | Display selected artwork until explicitly changed; preserve selection after restart. |
| D02 | Portrait handheld mode | P0 | 0 | Validate inherited portrait reader/navigation and controls on Sticky. |
| D03 | Automatic landscape desktop mode | P2 | 6 | Only after IMU tests show reliable placement inference (earlier if Phase 0 results are strong); never exits active reading; restore prior context. |
| D04 | Customizable desktop widgets | P2 | 4 | Select/reorder supported widgets via companion; render a simple fallback offline. |
| D05 | Adaptive connectivity | P0 | 3 | Mode/power-dependent sync policy; batch sync, no Wi-Fi and BLE at once; queued events; no guarantee of live events in deep sleep. |
| D06 | Adaptive power management | P0 | 1 | Retain inherited sleep/wake; measure against baseline; avoid excessive refresh/radio use; refine in later phases. |
| D07 | Manual mode switch | P0 | 1 | Explicit handheld/desk switch; later takes precedence over any automatic inference; persist setting. |
| D08 | Simple desk screen *(new)* | P1 | 1 | Landscape screen with clock, tasks and focus timer; task slot shows a placeholder until P02 lands in v0.2. |
| D09 | On-SD record format *(new)* | P0 | 2 | Documented file format for all local records with stable IDs and a schema version; survives restart and partial writes; recorded as an ADR. |

## Phase 0 — Establish the CrossPoint import (start here, ~2–3 weeks)

Goal: build and validate unmodified upstream firmware on actual reTerminal Sticky hardware before adding features.

1. Import https://github.com/crosspoint-reader/crosspoint-reader as a single snapshot commit; choose a stable Sticky-supporting release/commit and pin its exact SHA and dependency/submodule revisions. Do not assume `develop` is stable.
2. Review upstream `AGENTS.md`, development docs, `platformio.ini`, licenses, hardware SDK and activity/navigation architecture at that revision. Preserve upstream rules and license notices.
3. Back up the SD card and establish a tested recovery path before flashing. Follow the pinned revision's device-specific flash instructions; do not relock USB or change boot security/fuses.
4. Install the upstream toolchain and build the unmodified `sticky` environment (`pio run -e sticky` where supported by the pinned revision). Record the commands, tool versions, build result and firmware size. Record the partition layout (app/OTA slots, filesystem size) and remaining headroom. Flash only with owner permission and the correct target/port.
5. On hardware, test representative EPUBs, library, bookmarks/resume, settings, touch/buttons, rotation, sleep/wake, SD storage, and inherited highlights, StarDict dictionary, web transfer, OPDS and OTA. Investigate IMU (LSM6DS3TR-C), RTC (PCF8563), microphone and buzzer access; record supported interfaces and limitations. Note whether IMU readings look good enough for later automatic landscape (D03).
6. Establish baseline memory (internal RAM and PSRAM), page-turn behavior and battery/power measurements with a repeatable scenario. Record recovery procedure, failures and unknowns. Save findings in a short `FIRMWARE_EVALUATION.md` when executing this phase.

Exit gate: reproducible build, verified device recovery, usable offline reader, recorded baseline and partition headroom, and a clear route to adding an independent activity. Hardware-dependent checks stay pending until physically tested. Owner confirms the gate before custom work.

## Phase 1 — First custom feature and device experience (v0.1)

Scope is deliberately small: Pomodoro, fixed artwork, a manual mode switch and a simple desk screen.

Implement Pomodoro (P05) **first**. Start with a minimal standalone activity using existing UI/navigation and timer facilities. Add configurable work/break, pause/stop and a buzzer completion cue. Verify that reader behavior and power management still work. If background timer/alarm wake is not proven, document the limitation rather than polling aggressively.

Then add fixed artwork (D01, reuse the existing lock screen where suitable), a manual handheld/desk switch (D07) and a simple landscape desk screen (D08: clock, tasks placeholder, focus timer). Automatic landscape switching (D03) is **not** part of v0.1. Keep inherited reader as the primary destination. Do not build any backend for this milestone.

Exit gate: independently usable e-reader with a working Pomodoro, fixed artwork, manual desk/handheld switch that does not interrupt books, and reliable sleep/wake. Compare against baseline. Tag v0.1.

## Phase 2 — Offline tools and reading enhancements (v0.2)

First define the on-SD record format (D09) with stable IDs and a schema version, recorded as an ADR; every new record type uses it. Then add/verify highlights, annotations, dictionary, reading statistics, personal to-do, recurring tasks, habits and manual expenses. Add focus sessions tied to an intent (P08), automatic habit ticks from reading/focus (P10) and buzzer nudges (P11). The desk screen task slot now shows today's tasks. Add only small navigation changes. Translation that requires a network/provider remains a later extra. Pomodoro continues to work without connectivity.

Exit gate: local functions are useful with phone, PC, Wi-Fi and AI absent; records survive normal restarts and carry stable IDs; reader regressions pass. Tag v0.2.

## Phase 3 — Automatic expenses (v0.3)

Goal: expenses get recorded without the owner logging them on the phone. Not a DompetKu replacement.

1. Minimal Android app (C01): permissioned notification listener for allowlisted bank/e-wallet apps; deterministic parsing of known formats; no OTPs or unnecessary message content; its own persistent queue so dismissing notifications loses nothing. Test against actual apps and Android version.
2. Sync (C07, D05): idempotent batch sync from phone to Sticky when Sticky is reachable, using stable IDs and acknowledgments; pick Wi-Fi or BLE by ADR; never both radios at once.
3. Sticky expense inbox (F07) with rule-based category suggestions (F03): one-tap confirm or quick fix; uncertain items stay pending.
4. Shutdown ritual (P09): tick habits, confirm expenses, trigger batch sync.
5. CSV export of expense records (F06).

Budgets, reconciliation and DompetKu integration are out of scope here. Investigate the exact DompetKu export/API only if it becomes useful; keep the existing workflow intact meanwhile.

Exit gate: transactions from supported apps reach the Sticky inbox after disconnection, phone restart or dismissed notifications, with no duplicates on repeated sync; parsing passes test fixtures; manual expenses still work offline; reader unaffected. Document unsupported formats and delays. Tag v0.3.

## Phase 4 — Brain dump, AI organization and PC companion (v0.4)

Headline: capture anything quickly, sort it later. On Sticky, free text and voice capture (P01) saves text plus audio to the inbox offline; transcription is added later (PC tool or configured provider). Distraction parking during focus (P06) and send-highlight-to-brain-dump (R09) feed the same inbox. A minimal PC-hosted service and web dashboard (C02) take captured items and propose a sorting into tasks, ideas, expenses and reminders (P12), rules first and an optional configured AI provider (C06); the owner confirms each suggestion before it is filed. The shutdown ritual gains an inbox review step. Add configurable desktop widgets (D04). Use existing file transfer/OPDS when suitable; avoid redundant protocols.

Exit gate: captures are never lost before confirmation; suggestions are never applied without owner confirmation; records synchronize after disconnection/restart without silent loss or duplication; everything except sorting works with AI disabled. Tag v0.4.

## Phase 5 — Connected everyday integration (v0.5)

Extend the Android companion: calendar sync (C03), filtered phone notifications (C04) with small indicators only, budgets (F04) and reconciliation (F05) of manual and automatic expenses, distinguishing refunds, transfers, top-ups and failures.

Exit gate: no full-screen reading interruption; correct transaction handling against test fixtures; CSV reconciliation; stale data clearly marked offline. Tag v0.5.

## Phase 6 — Personal refinement (v1.0)

Add knowledge rediscovery, daily/weekly review, optional habit suggestions with approval, and automatic landscape desktop mode (D03) if IMU testing supports it. Refine widgets, battery behavior and UX using actual usage. No separate journaling app unless the owner requests it. Avoid productivity scores and engagement mechanics.

Exit gate: reviews use genuine recorded data, suggestions are optional, reading remains uninterrupted, power/UX changes are measured. Keep, simplify or disable features based on real usefulness. Tag v1.0.

## Phase 7 — Optional AI and knowledge extras (post-1.0)

Only if still wanted after v1.0: explain selected text (R05), connected translation (R04), finite sourced personal newspaper (R08), receive-only agent result/status (C05) and read-only Jira items (C08). Deliver longer agent reports as offline reading material where practical. Never assume a ChatGPT subscription includes external API usage. Protect secrets; use minimum necessary content and explicit configuration. Prefer rules for deterministic tasks.

Exit gate: each extra works with the owner's selected provider; disabling AI or losing connectivity doesn't break the offline core; no agent commands or approvals are exposed.

## Open decisions / blockers

- Exact stable CrossPoint commit, submodule/toolchain versions, inherited feature coverage, partition layout and resource headroom: phase 0.
- Physical flash/recovery, hardware access, IMU-based placement and wake/alarm capability: hardware testing required.
- Specific UI layout, button mapping, sleep policy and acceptable power budget: evaluate on hardware.
- On-SD record format and schema versioning: phase 2 ADR. Sync transport (Wi-Fi versus BLE), acknowledgments and conflict handling: phase 3 ADR.
- Supported banking/e-wallet notification formats and Android restrictions: phase 3. Exact DompetKu app/export and calendar provider: later, only if needed.
- AI provider, credentials, transcription mechanism and costs for brain dump organization: phase 4; no mandatory paid services.
- Upstream update cadence, independent firmware identity/versioning and OTA behavior: settle before distributing custom updates.

## References to verify against the pinned revision

- [CrossPoint repository](https://github.com/crosspoint-reader/crosspoint-reader) and [releases](https://github.com/crosspoint-reader/crosspoint-reader/releases)
- [Development setup](https://github.com/crosspoint-reader/crosspoint-reader/blob/develop/docs/contributing/getting-started.md), [build profiles](https://github.com/crosspoint-reader/crosspoint-reader/blob/develop/platformio.ini), [FreeInkUI guide](https://github.com/crosspoint-reader/crosspoint-reader/blob/develop/docs/contributing/touch-and-ui.md)
- [Upstream agent guide](https://github.com/crosspoint-reader/crosspoint-reader/blob/develop/AGENTS.md), [upstream scope](https://github.com/crosspoint-reader/crosspoint-reader/blob/develop/SCOPE.md), [licenses](https://github.com/crosspoint-reader/crosspoint-reader/tree/develop/licenses)
- [Official Seeed hardware repository](https://github.com/Seeed-Projects/OSHW-reTerminal-Sticky), [Moments orientation reference](https://makestreme.github.io/moments/)
- [Android notification listener](https://developer.android.com/reference/android/service/notification/NotificationListenerService)

The `develop` links are discovery references, not pinned build inputs. Current upstream documents confirm Sticky support and a `sticky` build environment, but the selected stable commit and inherited behavior have not yet been validated locally.
