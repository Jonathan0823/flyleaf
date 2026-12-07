#include "TrustedTime.h"

#include <Arduino.h>
#include <Logging.h>
#include <Preferences.h>
#include <esp_sntp.h>
#ifdef SIMULATOR
#include <chrono>
#else
#include <esp_timer.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace trustedtime {

namespace {

// Below this the clock was obviously never set (2025-01-01 UTC).
constexpr int64_t MIN_VALID_EPOCH = 1735689600LL;
// Above this a value is a fault, not a date (2100-01-01 UTC). Every supported
// RTC chip stops at 2099, so anything past this is a dead battery or a corrupt read --
// and the floor never lowers again, so adopting one would lock every real clock
// out from then on.
constexpr int64_t MAX_VALID_EPOCH = 4102444800LL;
// How far ahead of the persisted floor an RTC may read. A chip whose calendar is
// a year past what we have already trusted is faulty rather than right, and the
// days either side cover a long power-off: past this the clock stays on the
// floor until SNTP answers.
constexpr int64_t MAX_RTC_LEAD_SECS = 31536000LL;
// NVS wear guard: only rewrite the floor when it moved by at least this much.
constexpr int64_t MIN_ADVANCE_SECS = 60;
// resync() leaves a gap below this alone (RTC resolution) and refuses one above the cap.
constexpr int64_t MIN_RESYNC_SECS = 2;
constexpr int64_t MAX_RESYNC_SECS = 600;

constexpr const char* PREFS_NAMESPACE = "cptime";
constexpr const char* PREFS_KEY = "floor";

// Latest time this boot has seen (or restored from NVS). trustedNow() never
// reports earlier, so a backward clock step (a bad SNTP answer, a manual set)
// cannot reopen an expired loan. Updated from the SNTP callback's lwIP task as
// well as the main task; 64-bit atomics are not lock-free on the C3.
int64_t ramFloor = 0;
portMUX_TYPE ramFloorLock = portMUX_INITIALIZER_UNLOCKED;

// Raises the in-RAM floor to `value` if higher; returns the resulting floor.
int64_t raiseFloor(const int64_t value) {
  portENTER_CRITICAL(&ramFloorLock);
  if (value > ramFloor) ramFloor = value;
  const int64_t floor = ramFloor;
  portEXIT_CRITICAL(&ramFloorLock);
  return floor;
}

int64_t readFloor() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/true)) return 0;
  const int64_t value = prefs.getLong64(PREFS_KEY, 0);
  prefs.end();
  return value;
}

void writeFloor(const int64_t value) {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  prefs.putLong64(PREFS_KEY, value);
  prefs.end();
}

// The latest SNTP sync, written from the lwIP task and read by the main loop under networkLock.
clockhandoff::NetworkTime network;
portMUX_TYPE networkLock = portMUX_INITIALIZER_UNLOCKED;

// SNTP sync callback (lwIP task context; Preferences/NVS is mutex-guarded).
void onTimeSynced(struct timeval* tv) {
  note();
  const int64_t epoch = tv ? static_cast<int64_t>(tv->tv_sec) : static_cast<int64_t>(time(nullptr));
  if (epoch < MIN_VALID_EPOCH || epoch > MAX_VALID_EPOCH) return;
#ifdef SIMULATOR  // no ESP-IDF timer on the host
  const auto sinceStart = std::chrono::steady_clock::now().time_since_epoch();
  const int64_t atUs = std::chrono::duration_cast<std::chrono::microseconds>(sinceStart).count();
#else
  const int64_t atUs = esp_timer_get_time();
#endif
  portENTER_CRITICAL(&networkLock);
  network.epoch = epoch;
  network.atUs = atUs;
  network.generation = network.generation + 1 != 0 ? network.generation + 1 : 1;
  portEXIT_CRITICAL(&networkLock);
}

void configureSntp() {
  // SNTP uses UTC epochs regardless of the display timezone. Copy TZ before
  // configTzTime replaces the environment entry, as HalClock::syncFromNTP does.
  const char* currentTz = getenv("TZ");
  char timezone[64];
  snprintf(timezone, sizeof(timezone), "%s", currentTz ? currentTz : "UTC0");
  configTzTime(timezone, "pool.ntp.org");
}

}  // namespace

void init() {
  sntp_set_time_sync_notification_cb(&onTimeSynced);
  const int64_t floor = readFloor();
  if (floor < MIN_VALID_EPOCH) return;
  raiseFloor(floor);
  if (static_cast<int64_t>(time(nullptr)) < floor) {
    // Cold boot reset the clock; resume from the floor so time keeps moving
    // forward across power cycles instead of restarting at epoch 0.
    timeval tv = {static_cast<time_t>(floor), 0};
    settimeofday(&tv, nullptr);
    LOG_DBG("TIME", "Clock restored to persisted floor");
  }
}

void note() {
  const int64_t now = static_cast<int64_t>(time(nullptr));
  if (now < MIN_VALID_EPOCH) return;
  raiseFloor(now);
  if (now - readFloor() >= MIN_ADVANCE_SECS) writeFloor(now);
}

void adopt(const int64_t epoch) {
  // Out of range: leave the clock and the floor exactly as they are.
  if (epoch < MIN_VALID_EPOCH || epoch > MAX_VALID_EPOCH) return;
  // Compared against the persisted floor, not the in-RAM one: boot calls this
  // before init(), so the in-RAM floor is still empty and the persisted value is
  // the only record of a time this device has already lived through.
  const int64_t stored = readFloor();
  if (stored >= MIN_VALID_EPOCH && epoch - stored > MAX_RTC_LEAD_SECS) return;
  // Deep sleep keeps the system clock, so a wake arrives with a live clock and
  // an empty floor while the RTC may be the older reading: whichever is newer
  // wins, and only inside the supported window.
  const int64_t now = static_cast<int64_t>(time(nullptr));
  const bool nowPlausible = now >= MIN_VALID_EPOCH && now <= MAX_VALID_EPOCH;
  const int64_t candidate = nowPlausible && now > epoch ? now : epoch;
  if (candidate < raiseFloor(0)) return;  // never rewind below a time we already trust
  raiseFloor(candidate);
  timeval tv = {static_cast<time_t>(candidate), 0};
  settimeofday(&tv, nullptr);
  if (candidate - readFloor() >= MIN_ADVANCE_SECS) writeFloor(candidate);
}

void resync(const int64_t rtcEpoch) {
  if (rtcEpoch < MIN_VALID_EPOCH || rtcEpoch > MAX_VALID_EPOCH) return;
  const int64_t gap = static_cast<int64_t>(time(nullptr)) - rtcEpoch;
  const int64_t size = gap < 0 ? -gap : gap;
  if (size < MIN_RESYNC_SECS || size > MAX_RESYNC_SECS) return;
  // The floor stays where it is: trustedNow() holds still for a backward step instead of rewinding.
  timeval tv = {static_cast<time_t>(rtcEpoch), 0};
  settimeofday(&tv, nullptr);
  raiseFloor(rtcEpoch);
  LOG_DBG("TIME", "System clock resynced to RTC (%+lld s)", static_cast<long long>(-gap));
}

void startSync() {
  if (esp_sntp_enabled()) return;  // running; the sync callback handles the rest
  configureSntp();
}

bool syncNow(const uint32_t timeoutMs) {
  // configureSntp() (configTzTime) restarts SNTP if already running.
  configureSntp();
  const unsigned long deadline = millis() + timeoutMs;
  while (sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED && static_cast<long>(deadline - millis()) > 0) {
    delay(100);
  }
  const bool synced = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
  if (synced) note();
  return synced;
}

clockhandoff::NetworkTime latestNetworkTime() {
  portENTER_CRITICAL(&networkLock);
  const clockhandoff::NetworkTime copy = network;
  portEXIT_CRITICAL(&networkLock);
  return copy;
}

int64_t trustedNow() {
  const int64_t now = static_cast<int64_t>(time(nullptr));
  // Never earlier than a time already seen; 0 while neither is trustworthy.
  const int64_t floor = raiseFloor(now >= MIN_VALID_EPOCH ? now : 0);
  return floor >= MIN_VALID_EPOCH ? floor : 0;
}

}  // namespace trustedtime
