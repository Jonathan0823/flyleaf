# Flyleaf — Vision

Status: agreed product direction; technical choices marked provisional.  
Revision: 0.2 | 2026-12-03  
Changes since 0.1: hardware facts and limits; owner priorities; slimmer v0.1 (manual mode switch, automatic landscape deferred); automatic expenses moved earlier with an expense inbox; AI focused on organizing a brain dump; small daily-loop features (shutdown ritual, focus intent, habit auto-ticks, buzzer nudges); working agreements.

## Purpose

Build a personal, distraction-free pocket e-reader and productivity companion for the Seeed reTerminal Sticky. Use a downstream fork of CrossPoint Reader as the firmware foundation. Preserve the reading experience; add personal tools incrementally rather than creating a new OS or reader engine.

The owner already has a reading habit and wants a portable alternative to physical books, not a system that forces reading. The device should be useful everywhere, including at a desk, reduce unnecessary social media/news browsing, help remember ideas and tasks, and simplify expense tracking. It is a single-user personal project, not a commercial product.

**Owner priorities, in order:** 1) reading, 2) focus timer, 3) automatic expenses, 4) habits and personal productivity. The device is used both at a desk during work and handheld for reading, so both contexts matter from v0.1. The development budget is about 7–10 hours per week; scope and sequencing must fit it.

## Hardware (Seeed reTerminal Sticky)

ESP32-S3, 32 MB flash, 8 MB PSRAM, 3.97" 800×480 4-grey e-ink, capacitive touch, 3 buttons, LSM6DS3TR-C IMU, PCF8563 RTC, PDM microphone, buzzer, 750 mAh battery, microSD, Wi-Fi and BLE 5.

The planned feature set fits this hardware. The real limits are:

- **Internal RAM (~512 KB):** large buffers belong in PSRAM; avoid running Wi-Fi and BLE at the same time.
- **Battery (750 mAh):** radios and refreshes are the main cost; sync in short batches rather than staying connected.
- **Screen and input:** a small screen with touch and 3 buttons favours short flows (tick, confirm, pick) over typing.
- **Flash layout:** the inherited CrossPoint partition layout (OTA app slots, filesystem) bounds firmware size; verify it in Phase 0.

CrossPoint already provides highlights, a StarDict dictionary, web file transfer, OPDS and OTA. Reuse these before building anything similar.

## Locked product decisions

- **Reading first:** EPUB reading, offline library, bookmarks and resume position must remain reliable even if every custom feature is disabled. Preserve inherited reader features and settings where practical.
- **Offline first:** reading, local capture, tasks, recurring routines, habits, focus timers and manual expenses work without AI, a phone, a PC or internet. Connected features may be delayed and queued.
- **Personalization:** standby displays one owner-selected photo or artwork until explicitly changed. Do not rotate images or replace the artwork with a dynamic dashboard while locked.
- **Orientation-aware:** portrait for handheld use; landscape desk screen for work. A manual mode switch comes first (v0.1). Automatic landscape switching is added only after the IMU has been tested on hardware and placement inference proves reliable. Reading must not be exited merely because the device rotates. Returning to portrait restores the prior handheld context where possible. Manual override always wins.
- **Reading interruptions:** a small, nonintrusive notification indicator when available; no automatic full-screen replacement of the book. Use short buzzer nudges, not screen takeovers, for timers, reminders and habits. Queue routine events silently. Allow important calls/messages, calendar reminders, personal reminders and agent updates; block distracting feeds and promotional alerts by default.
- **Quick capture (brain dump):** free voice and text capture for anything: ideas, tasks, reminders, expenses. Capture first, organize later; do not require AI or categorization before saving. Start with text plus saved audio; transcription comes later. Focus mode and reading use the same inbox (park a distraction, send a highlight to the brain dump).
- **Productivity:** support planning and execution. Project work stays in Jira; Sticky keeps a small personal to-do list and habits, not a full task manager. Showing selected Jira items is an optional later addition. Owner-defined recurring tasks and habits first; suggestions later require owner approval. Track reading, exercise, expense recording and configurable other habits; reading and focus sessions can tick their habits automatically.
- **Daily loop:** a focus session starts from an intent (pick a task or write one line) and logs the outcome. A short end-of-day shutdown ritual (about 2 minutes) ticks habits, reviews the inbox and confirms expenses. No morning card.
- **Finance:** the pain is having no time to log expenses, so the goal is automatic capture, not a DompetKu replacement. A small Android app reads allowlisted bank notifications, keeps its own queue (notifications may be dismissed) and batch-syncs when Sticky is reachable, for example during the shutdown ritual. Sticky shows an expense inbox for one-tap confirm or fix. Manual entry remains the offline fallback. Budgets, reconciliation and CSV workflows come later. Existing DompetKu workflow remains intact. No direct bank credentials or automated financial transactions.
- **Connected ecosystem:** Android companion (first for expenses) and PC web dashboard. Adaptive connectivity according to device mode; reliable offline queue. PC-hosted service is acceptable; optional free/inexpensive cloud hosting and phone relay are acceptable. Do not mandate cloud hosting.
- **AI:** its main job is organizing the brain dump: sorting captured items (on PC/via a provider) into tasks, ideas, expenses and reminders that the owner confirms. Owner-configurable and identifiable provider, optional per feature; external inference/transcription rather than on-device LLM. Explaining selected text, translation, the personal newspaper and agent status are last-phase extras. Agent integration is for receiving updates and results, not initiating tasks, executing commands or approving actions. No unrestricted access to personal data.
- **Knowledge:** retain highlights and annotations, enable dictionary/translation, reading statistics, knowledge rediscovery and (later) a finite personal newspaper with sources, not an endless feed. Journaling is not a standalone requirement; optional reflections can use the existing capture inbox.
- **Cost and data:** no mandatory recurring software fee for the offline core. Portable exports, owner-controlled storage and backups; protect private notes, transaction information and credentials.

## Operating experience

| State | Display and behavior |
|---|---|
| Standby / locked | Fixed selected artwork; avoid unnecessary refresh and wireless activity. |
| Reading | Portrait by default; preserve book and progress, support reader orientation; show only a subtle notification indicator. |
| Personal | Quick access to today's tasks, habits, capture, timer, expense inbox and brain dump. |
| Desktop | Landscape. v0.1: simple desk screen with clock, tasks and focus timer, entered by manual switch. Later: configurable widgets such as upcoming calendar event and agent status; connectivity adapts to power and mode. |

Proposed transition defaults (once automatic switching is enabled): infer desk placement using stable orientation, motion and charging state if available; apply a configurable stability delay; flat placement alone need not switch modes. Explicit mode choice/lock and active reading take precedence over automatic transitions. Do not claim that an IMU directly recognizes a desk. Validate behavior on actual hardware, including left/right landscape, pickup and accidental rotation. A focus timer is an overlay/session, not necessarily a separate navigation mode; it may continue while reading and suppress nonessential notifications.

## Scope and implementation boundaries

The 45 features in [ROADMAP.md](ROADMAP.md) are the complete long-term baseline, not the MVP. First prove the fork, then implement a small Pomodoro feature as the first custom feature (a standalone activity). Each milestone must leave an independently usable reader.

Do not build a new EPUB engine, replace CrossPoint wholesale, add a general smartphone app grid, implement autonomous agent control, run an LLM on the ESP32, collect bank credentials, introduce mandatory subscriptions or multi-user/enterprise infrastructure. Do not turn Sticky into a full task manager or a DompetKu replacement, and do not add a morning card. Avoid extensive hardware modifications and speculative abstractions. No dedicated journaling app unless separately approved.

## Technical direction (fork locked; remaining implementation choices provisional)

- Firmware: CrossPoint downstream fork, C/C++, upstream build system and FreeInkUI conventions at the selected revision. Isolate custom modules; minimize changes to reader internals and retain a path to upstream updates.
- Local records: define an on-SD record format with stable IDs and a schema version in Phase 2, before any sync exists, so later sync and migrations do not need a rewrite.
- Companion: a small Android app first (expense capture and batch sync), then a local-first PC service and web UI; possible Python/FastAPI, SQLite, Markdown-compatible knowledge export and Kotlin/Jetpack Compose. These are candidates, not obligations. Prefer existing upstream mechanisms and simple dependencies. Wi-Fi/REST and BLE are candidates (not both at once); transport and data ownership/conflict policy need validation.
- Sync is idempotent: every record carries a stable ID, so a repeated batch never creates duplicates.
- Keep credentials on trusted companion infrastructure where possible. Allowlist notification sources; exclude OTPs and authentication secrets; process known expense formats with deterministic rules before optional AI. Uncertain transactions require review; don't double count transfers/top-ups or failed payments.
- Adaptive power: deep sleep and live wireless availability are competing requirements. Never promise immediate delivery when disconnected/asleep. Preserve pending events and sync when reachable; measure before fixing intervals or battery targets.

## Working agreements

No PRD: this vision and the roadmap are the planning documents. Technical decisions are recorded as short ADRs in `planning/decisions/` when a phase needs them. One milestone is active at a time; milestones are timeboxed rather than dated, and each finished milestone gets a tagged release. Details are in [ROADMAP.md](ROADMAP.md).

## Success criteria

Reliable offline reading, no full-screen reading interruptions, quick access to capture and simple tasks, expenses captured without manual logging, persistent records across restarts, no duplicate synced events, safe recovery from firmware updates, and a usable personal tool without any AI subscription. Suggested UX targets (not measured commitments): resume reading within two actions, one capture shortcut from most active screens, confirm an auto-captured expense in one tap, manual expense entry within 10 seconds, shutdown ritual in about 2 minutes. Establish baseline power and memory measurements before choosing numerical budgets.

See [ROADMAP.md](ROADMAP.md) for feature sequencing and [AGENTS.md](../AGENTS.md) for development rules.
