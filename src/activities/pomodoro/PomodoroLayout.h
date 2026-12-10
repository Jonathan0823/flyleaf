#pragma once

#include <algorithm>

// Pure geometry of the Pomodoro screen: the open countdown ring, the info lines and the buttons, for the
// handheld (ring on top, buttons below) and the desk (ring on the left, a 2 px rule, the buttons on the right).
// No firmware headers, so it is host-tested.
namespace pomodorolayout {

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
};

struct Ring {
  int cx = 0;
  int cy = 0;
  int outerR = 0;     // the thick arc's outer radius
  int thickness = 0;  // the thick arc's width
};

constexpr int kGap = 10;      // between buttons, both ways
constexpr int kMetaGap = 12;  // between the ring, the info lines and the buttons
constexpr int kTickPad = 14;  // the tick marks live this far outside the arc
constexpr int kRuleWidth = 2;
constexpr int kRuleGap = 28;  // rule to either side
constexpr int kThickHandheld = 16;
constexpr int kThickDesk = 14;
constexpr int kPrimaryH = 52;
constexpr int kPrimaryHDesk = 48;
constexpr int kRowH = 44;
constexpr int kRowHDesk = 38;

inline int thickness(const bool desk) { return desk ? kThickDesk : kThickHandheld; }
inline int primaryHeight(const bool desk) { return desk ? kPrimaryHDesk : kPrimaryH; }
inline int rowHeight(const bool desk) { return desk ? kRowHDesk : kRowH; }

// The session actions under the main button, in display order.
enum class SessionAction { Skip, Stop, Context };

constexpr int kMaxSessionActions = 3;

// Fills `out` (room for kMaxSessionActions) with the actions to show and returns how many: Skip when skippable, Stop
// when not idle (also during a stop confirmation, in the same slot), then the context action (Intent or Outcome) when
// there is one.
inline int sessionActions(const bool idle, const bool skippable, const bool contextual,
                          SessionAction out[kMaxSessionActions]) {
  int n = 0;
  if (skippable) out[n++] = SessionAction::Skip;
  if (!idle) out[n++] = SessionAction::Stop;
  if (contextual) out[n++] = SessionAction::Context;
  return n;
}

// The buttons block, top to bottom: the settings line, the primary button, then one row of `actionCount` actions.
inline int buttonsHeight(const bool desk, const int actionCount) {
  int h = rowHeight(desk) + kGap + primaryHeight(desk);
  if (actionCount > 0) h += kGap + rowHeight(desk);
  return h;
}

// The full-width settings line at the top of the block.
inline Box settingsLineCell(const Box& zone, const bool desk) { return Box{zone.x, zone.y, zone.w, rowHeight(desk)}; }

// The main button, directly under the settings line.
inline Box primaryCell(const Box& zone, const bool desk) {
  return Box{zone.x, zone.y + rowHeight(desk) + kGap, zone.w, primaryHeight(desk)};
}

// Action `index` of `count` (1 to 3): one row under the main button, equal widths.
inline Box actionCell(const Box& zone, const bool desk, const int index, const int count) {
  const int w = (zone.w - (count - 1) * kGap) / count;
  const int top = zone.y + rowHeight(desk) + kGap + primaryHeight(desk) + kGap;
  return Box{zone.x + index * (w + kGap), top, w, rowHeight(desk)};
}

// Which text the settings line shows beside "Edit ›": the full form when it fits, else the short form, else the
// short form cut with an ellipsis.
enum class SettingsTextForm { Full, Short, Clip };

inline SettingsTextForm settingsTextForm(const int fullW, const int shortW, const int availW) {
  if (fullW <= availW) return SettingsTextForm::Full;
  if (shortW <= availW) return SettingsTextForm::Short;
  return SettingsTextForm::Clip;
}

struct Layout {
  Box ringArea;  // where the ring is fitted
  Box meta;      // the info lines
  Box buttons;   // the buttons block (height 0 without touch)
  Box rule;      // desk only: the 2 px rule (width 0 on the handheld)
};

// `metaH` and `buttonsH` are the heights of the info lines and the buttons block (0 for none).
inline Layout compute(const Box& body, const bool desk, const int metaH, const int buttonsH) {
  Layout l;
  if (!desk) {
    l.buttons = Box{body.x, body.y + body.h - buttonsH, body.w, buttonsH};
    const int below = buttonsH > 0 ? buttonsH + kMetaGap : 0;
    l.meta = Box{body.x, body.y + body.h - below - metaH, body.w, metaH};
    const int ringH = std::max(0, l.meta.y - (metaH > 0 ? kMetaGap : 0) - body.y);
    l.ringArea = Box{body.x, body.y, body.w, ringH};
    return l;
  }
  const int leftW = body.w * 55 / 100;
  l.ringArea = Box{body.x, body.y, leftW - kRuleGap, body.h};
  l.rule = Box{body.x + leftW, body.y, kRuleWidth, body.h};
  const int colX = l.rule.x + kRuleWidth + kRuleGap;
  const int colW = std::max(0, body.x + body.w - colX);
  const int groupH = metaH + (metaH > 0 && buttonsH > 0 ? kMetaGap : 0) + buttonsH;
  const int top = body.y + std::max(0, (body.h - groupH) / 2);
  l.meta = Box{colX, top, colW, metaH};
  l.buttons = Box{colX, top + metaH + (metaH > 0 ? kMetaGap : 0), colW, buttonsH};
  return l;
}

// The biggest ring that fits `area` with its tick marks and, under the two ends of the gap, a label `endLabelH` tall.
// The ring spans 1.7071 radii from its top to the bottom of the arc ends (270 degrees, the gap at the bottom).
inline Ring fitRing(const Box& area, const int endLabelH, const int thick) {
  Ring ring;
  ring.thickness = thick;
  const int byWidth = area.w / 2 - kTickPad;
  const int byHeight = ((area.h - kTickPad - endLabelH - 1) * 10000) / 17071;
  ring.outerR = std::max(0, std::min(byWidth, byHeight));
  const int extent = kTickPad + ring.outerR + ring.outerR * 7071 / 10000 + 1 + endLabelH;
  ring.cx = area.x + area.w / 2;
  ring.cy = area.y + kTickPad + ring.outerR + std::max(0, (area.h - extent) / 2);
  return ring;
}

// The whole minutes the ring shows: left and the phase's length.
struct RingState {
  int minutesLeft = 0;
  int phaseMinutes = 0;
};

// Idle: a full ring of the work length. Running or paused: whole minutes left (rounded up, like the number) over the
// running phase's length, so a pause freezes it. Ended: empty, over the phase that ended.
inline RingState ringState(const bool idle, const bool awaitingNext, const int workMinutes, const long phaseSeconds,
                           const long remainingSeconds) {
  RingState s;
  if (idle) {
    s.minutesLeft = s.phaseMinutes = workMinutes;
    return s;
  }
  s.phaseMinutes = static_cast<int>((phaseSeconds + 59) / 60);
  s.minutesLeft = awaitingNext ? 0 : static_cast<int>((remainingSeconds + 59) / 60);
  s.minutesLeft = std::clamp(s.minutesLeft, 0, s.phaseMinutes);
  return s;
}

}  // namespace pomodorolayout
