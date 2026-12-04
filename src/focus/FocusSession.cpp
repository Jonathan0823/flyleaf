#include "FocusSession.h"

#include <algorithm>

namespace {

uint32_t fnv1a(const uint8_t* data, size_t size) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < size; i++) {
    hash ^= data[i];
    hash *= 16777619u;
  }
  return hash;
}

void putU16(uint8_t* out, uint16_t value) {
  out[0] = static_cast<uint8_t>(value & 0xFF);
  out[1] = static_cast<uint8_t>(value >> 8);
}

void putU32(uint8_t* out, uint32_t value) {
  for (int i = 0; i < 4; i++) out[i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFF);
}

void putU64(uint8_t* out, uint64_t value) {
  for (int i = 0; i < 8; i++) out[i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFF);
}

uint16_t getU16(const uint8_t* in) { return static_cast<uint16_t>(in[0] | (in[1] << 8)); }

uint32_t getU32(const uint8_t* in) {
  uint32_t value = 0;
  for (int i = 0; i < 4; i++) value |= static_cast<uint32_t>(in[i]) << (8 * i);
  return value;
}

uint64_t getU64(const uint8_t* in) {
  uint64_t value = 0;
  for (int i = 0; i < 8; i++) value |= static_cast<uint64_t>(in[i]) << (8 * i);
  return value;
}

}  // namespace

uint16_t FocusSession::clampMinutes(const uint32_t minutes, const uint16_t maxMinutes) {
  return static_cast<uint16_t>(std::clamp<uint32_t>(minutes, kMinMinutes, maxMinutes));
}

void FocusSession::setLengths(const uint32_t workMinutes, const uint32_t breakMinutes) {
  workMin = clampMinutes(workMinutes, kMaxWorkMinutes);
  breakMin = clampMinutes(breakMinutes, kMaxBreakMinutes);
}

void FocusSession::startWork(const int64_t now) {
  if (currentPhase == Phase::Idle) completed = 0;
  currentPhase = Phase::Work;
  currentStatus = Status::Running;
  phaseSeconds = static_cast<uint32_t>(workMin) * 60u;
  pausedRemaining = 0;
  endEpoch = now + phaseSeconds;
}

int64_t FocusSession::remainingSeconds(const int64_t now) const {
  if (currentPhase == Phase::Idle) return 0;
  if (currentStatus == Status::Paused) return std::min<int64_t>(pausedRemaining, phaseSeconds);
  if (currentStatus != Status::Running) return 0;
  return std::clamp<int64_t>(endEpoch - now, 0, phaseSeconds);
}

void FocusSession::pause(const int64_t now) {
  if (!isRunning()) return;
  pausedRemaining = static_cast<uint32_t>(remainingSeconds(now));
  currentStatus = Status::Paused;
  endEpoch = 0;
}

void FocusSession::resume(const int64_t now) {
  if (currentPhase == Phase::Idle || currentStatus != Status::Paused) return;
  currentStatus = Status::Running;
  endEpoch = now + pausedRemaining;
  pausedRemaining = 0;
}

FocusSession::EventResult FocusSession::endPhase(const int64_t endedAt, const bool late) {
  EventResult result;
  result.late = late;
  switch (currentPhase) {
    case Phase::Work:
      result.event = Event::WorkEnded;
      if (completed < UINT16_MAX) completed++;
      break;
    case Phase::Break:
      result.event = Event::BreakEnded;
      break;
    case Phase::Idle:
      return {};
  }
  currentStatus = Status::AwaitingNext;
  pausedRemaining = 0;
  endEpoch = endedAt;
  return result;
}

FocusSession::EventResult FocusSession::skip(const int64_t now) {
  if (currentPhase == Phase::Idle || currentStatus == Status::AwaitingNext) return {};
  return endPhase(now, true);
}

void FocusSession::stop() {
  currentPhase = Phase::Idle;
  currentStatus = Status::AwaitingNext;
  endEpoch = 0;
  phaseSeconds = 0;
  pausedRemaining = 0;
  completed = 0;
}

void FocusSession::startNext(const int64_t now) {
  if (currentPhase == Phase::Idle || currentStatus != Status::AwaitingNext) return;
  currentPhase = currentPhase == Phase::Work ? Phase::Break : Phase::Work;
  currentStatus = Status::Running;
  phaseSeconds = static_cast<uint32_t>(currentPhase == Phase::Work ? workMin : breakMin) * 60u;
  endEpoch = now + phaseSeconds;
}

FocusSession::EventResult FocusSession::advance(const int64_t now) {
  if (!isRunning()) return {};
  if (now >= endEpoch) return endPhase(endEpoch, now - endEpoch > kLateGraceSeconds);
  // Clock jumped backwards: never leave more than one full phase on the clock.
  if (endEpoch - now > static_cast<int64_t>(phaseSeconds)) endEpoch = now + phaseSeconds;
  return {};
}

void FocusSession::serialise(uint8_t (&out)[kRecordSize]) const {
  std::fill(out, out + kRecordSize, static_cast<uint8_t>(0));
  out[0] = kSchemaVersion;
  out[1] = static_cast<uint8_t>(currentPhase);
  out[2] = static_cast<uint8_t>(currentStatus);
  putU16(out + 4, workMin);
  putU16(out + 6, breakMin);
  putU16(out + 8, completed);
  putU32(out + 12, phaseSeconds);
  putU32(out + 16, pausedRemaining);
  putU64(out + 20, static_cast<uint64_t>(endEpoch));
  putU32(out + 28, fnv1a(out, 28));
}

bool FocusSession::restore(const uint8_t* const data, const size_t size) {
  *this = FocusSession();
  if (data == nullptr || size != kRecordSize) return false;
  if (data[0] != kSchemaVersion) return false;
  if (getU32(data + 28) != fnv1a(data, 28)) return false;
  if (data[1] > static_cast<uint8_t>(Phase::Break) || data[2] > static_cast<uint8_t>(Status::AwaitingNext)) {
    return false;
  }
  const uint16_t work = getU16(data + 4);
  const uint16_t brk = getU16(data + 6);
  if (work < kMinMinutes || work > kMaxWorkMinutes || brk < kMinMinutes || brk > kMaxBreakMinutes) return false;
  const uint32_t length = getU32(data + 12);
  const uint32_t paused = getU32(data + 16);
  if (length > static_cast<uint32_t>(kMaxWorkMinutes) * 60u || paused > length) return false;

  FocusSession restored;
  restored.workMin = work;
  restored.breakMin = brk;
  restored.completed = getU16(data + 8);
  restored.currentPhase = static_cast<Phase>(data[1]);
  restored.currentStatus = static_cast<Status>(data[2]);
  restored.phaseSeconds = length;
  restored.pausedRemaining = paused;
  restored.endEpoch = static_cast<int64_t>(getU64(data + 20));
  if (restored.currentPhase == Phase::Idle) {
    restored.currentStatus = Status::AwaitingNext;
  } else if (length == 0) {
    return false;
  }
  *this = restored;
  return true;
}
