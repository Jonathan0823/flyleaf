#include <gtest/gtest.h>

#include <cstdlib>

#include "activities/pomodoro/PomodoroLayout.h"
#include "components/FlyleafArc.h"

using namespace flyleafarc;

TEST(FlyleafArc, EndAnglesOfTheRing) {
  EXPECT_EQ(endAngle(kStartDeg, kSweepDeg), 135);  // bottom-right
  EXPECT_EQ(endAngle(kStartDeg, 0), 225);
  EXPECT_EQ(endAngle(kStartDeg, 90), 315);
  EXPECT_EQ(endAngle(kStartDeg, 135), 0);  // wraps past the top
  EXPECT_EQ(endAngle(0, 360), 0);
}

TEST(FlyleafArc, SweepFollowsWholeMinutes) {
  EXPECT_EQ(sweepForMinutes(25, 25), 270);
  EXPECT_EQ(sweepForMinutes(30, 25), 270);  // never past the full ring
  EXPECT_EQ(sweepForMinutes(0, 25), 0);
  EXPECT_EQ(sweepForMinutes(-3, 25), 0);
  EXPECT_EQ(sweepForMinutes(5, 0), 0);
  EXPECT_EQ(sweepForMinutes(18, 25), 194);  // 194.4
  EXPECT_EQ(sweepForMinutes(1, 60), 5);     // 4.5 rounds up
  EXPECT_EQ(sweepForMinutes(30, 60), 135);  // half the time, half the ring
}

TEST(FlyleafArc, TicksSpanTheRingEndToEnd) {
  EXPECT_EQ(tickAngle(0), kStartDeg);
  EXPECT_EQ(tickAngle(kTickSegments), endAngle(kStartDeg, kSweepDeg));
  EXPECT_EQ(tickAngle(3), 315);
}

TEST(FlyleafArc, PointAtCompassDirections) {
  const Point top = pointAt(100, 100, 50, 0);
  EXPECT_EQ(top.x, 100);
  EXPECT_EQ(top.y, 50);
  const Point right = pointAt(100, 100, 50, 90);
  EXPECT_EQ(right.x, 150);
  EXPECT_EQ(right.y, 100);
  const Point bottom = pointAt(100, 100, 50, 180);
  EXPECT_EQ(bottom.x, 100);
  EXPECT_EQ(bottom.y, 150);
  const Point start = pointAt(100, 100, 50, kStartDeg);
  EXPECT_EQ(start.x, 65);
  EXPECT_EQ(start.y, 135);
}

TEST(FlyleafArc, FullRingLeavesTheGapAtTheBottom) {
  const Span ring(kStartDeg, kSweepDeg);
  EXPECT_TRUE(ring.contains(0, -10));  // top
  EXPECT_TRUE(ring.contains(10, 0));   // right
  EXPECT_TRUE(ring.contains(-10, 0));  // left
  EXPECT_TRUE(ring.contains(8, 4));    // right, just below the middle
  EXPECT_FALSE(ring.contains(0, 10));  // straight down: in the gap
  EXPECT_FALSE(ring.contains(3, 10));
  EXPECT_FALSE(ring.contains(-3, 10));
}

TEST(FlyleafArc, ShortArcStartsAtTheStartAndStopsAtItsEnd) {
  const Span arc(kStartDeg, 90);       // 225 -> 315: the lower left up to the upper left
  EXPECT_TRUE(arc.contains(-10, 0));   // 270, inside
  EXPECT_TRUE(arc.contains(-10, 3));   // just after the start
  EXPECT_FALSE(arc.contains(0, -10));  // 0 / 360, past the end
  EXPECT_FALSE(arc.contains(10, 0));
  EXPECT_FALSE(arc.contains(0, 10));  // before the start
}

TEST(FlyleafArc, EmptyAndFullSweeps) {
  EXPECT_FALSE(Span(kStartDeg, 0).contains(0, -10));
  EXPECT_TRUE(Span(kStartDeg, 360).contains(0, 10));
}

TEST(FlyleafArc, HalfRingIsTheRightHalf) {
  const Span half(0, 180);
  EXPECT_TRUE(half.contains(10, 0));
  EXPECT_FALSE(half.contains(-10, 0));
}

using namespace pomodorolayout;

TEST(PomodoroRingState, IdleIsAFullRingOfTheWorkLength) {
  const RingState s = ringState(true, false, 25, 0, 0);
  EXPECT_EQ(s.minutesLeft, 25);
  EXPECT_EQ(s.phaseMinutes, 25);
}

TEST(PomodoroRingState, RunningCountsWholeMinutesUp) {
  const RingState s = ringState(false, false, 25, 25 * 60, 18 * 60 - 20);  // 17 min 40 s left shows 18
  EXPECT_EQ(s.minutesLeft, 18);
  EXPECT_EQ(s.phaseMinutes, 25);
  EXPECT_EQ(sweepForMinutes(s.minutesLeft, s.phaseMinutes), 194);
}

TEST(PomodoroRingState, PausedKeepsTheRunningPhaseLength) {
  // The Preset changed while a 50 minute phase was paused: the ring still measures that phase.
  const RingState s = ringState(false, false, 25, 50 * 60, 30 * 60);
  EXPECT_EQ(s.phaseMinutes, 50);
  EXPECT_EQ(s.minutesLeft, 30);
}

TEST(PomodoroRingState, EndedIsEmpty) {
  const RingState s = ringState(false, true, 25, 25 * 60, 0);
  EXPECT_EQ(s.minutesLeft, 0);
  EXPECT_EQ(s.phaseMinutes, 25);
  EXPECT_EQ(sweepForMinutes(s.minutesLeft, s.phaseMinutes), 0);
}

TEST(PomodoroRingState, BreakShowsTheBreakLength) {
  const RingState s = ringState(false, false, 25, 5 * 60, 5 * 60);
  EXPECT_EQ(s.minutesLeft, 5);
  EXPECT_EQ(s.phaseMinutes, 5);
  EXPECT_EQ(sweepForMinutes(5, 5), 270);
}

namespace {
bool inside(const Box& outer, const Box& b) {
  return b.x >= outer.x && b.y >= outer.y && b.x + b.w <= outer.x + outer.w && b.y + b.h <= outer.y + outer.h;
}
bool apart(const Box& a, const Box& b) {
  return a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
}
}  // namespace

TEST(PomodoroLayout, RingFitsItsAreaWithTicksAndEndLabels) {
  const Box areas[] = {{24, 100, 432, 360}, {40, 100, 380, 300}, {0, 0, 200, 200}, {10, 20, 432, 150}};
  for (const Box& area : areas) {
    const Ring r = fitRing(area, 26, 16);
    ASSERT_GT(r.outerR, 0);
    EXPECT_GE(r.cx - r.outerR - kTickPad, area.x);
    EXPECT_LE(r.cx + r.outerR + kTickPad, area.x + area.w);
    EXPECT_GE(r.cy - r.outerR - kTickPad, area.y);
    EXPECT_LE(r.cy + r.outerR * 7071 / 10000 + 26, area.y + area.h);
  }
}

TEST(PomodoroLayout, TinyAreaGivesNoRing) { EXPECT_EQ(fitRing(Box{0, 0, 20, 20}, 26, 16).outerR, 0); }

TEST(PomodoroLayout, ButtonsHeightAddsOneActionRow) {
  EXPECT_EQ(buttonsHeight(false, 0), kRowH + kGap + kPrimaryH);
  for (int count = 1; count <= 3; ++count) {
    EXPECT_EQ(buttonsHeight(false, count), kRowH + kGap + kPrimaryH + kGap + kRowH) << count;
    EXPECT_EQ(buttonsHeight(true, count), kRowHDesk + kGap + kPrimaryHDesk + kGap + kRowHDesk) << count;
  }
}

TEST(PomodoroLayout, IdleShowsNoSessionActions) {
  SessionAction out[kMaxSessionActions];
  EXPECT_EQ(sessionActions(true, false, false, out), 0);
}

// Idle is when the Intent for the next work phase is set, so it stays reachable on touch boards.
TEST(PomodoroLayout, IdleKeepsTheIntentAction) {
  SessionAction out[kMaxSessionActions];
  ASSERT_EQ(sessionActions(true, false, true, out), 1);
  EXPECT_EQ(out[0], SessionAction::Context);
}

TEST(PomodoroLayout, RunningShowsSkipAndStop) {
  SessionAction out[3];
  ASSERT_EQ(sessionActions(false, true, false, out), 2);
  EXPECT_EQ(out[0], SessionAction::Skip);
  EXPECT_EQ(out[1], SessionAction::Stop);
}

TEST(PomodoroLayout, RunningWithContextShowsSkipStopThenContext) {
  SessionAction out[3];
  ASSERT_EQ(sessionActions(false, true, true, out), 3);
  EXPECT_EQ(out[0], SessionAction::Skip);
  EXPECT_EQ(out[1], SessionAction::Stop);
  EXPECT_EQ(out[2], SessionAction::Context);
}

TEST(PomodoroLayout, EndedShowsStopOnly) {
  SessionAction out[3];
  ASSERT_EQ(sessionActions(false, false, false, out), 1);
  EXPECT_EQ(out[0], SessionAction::Stop);
}

TEST(PomodoroLayout, BlockOrderIsSettingsLineThenMainButtonThenActions) {
  for (const bool desk : {false, true}) {
    const Box zone{24, 400, 432, buttonsHeight(desk, 3)};
    const Box line = settingsLineCell(zone, desk);
    const Box main = primaryCell(zone, desk);
    const Box action = actionCell(zone, desk, 0, 3);
    EXPECT_EQ(line.y, zone.y) << desk;
    EXPECT_EQ(line.x, zone.x);
    EXPECT_EQ(line.w, zone.w);
    EXPECT_EQ(line.h, rowHeight(desk));
    EXPECT_EQ(main.y, line.y + line.h + kGap) << desk;
    EXPECT_EQ(main.h, primaryHeight(desk));
    EXPECT_EQ(action.y, main.y + main.h + kGap) << desk;
    EXPECT_EQ(action.y + action.h, zone.y + zone.h) << desk;
  }
}

TEST(PomodoroLayout, WithoutActionsTheMainButtonEndsTheBlock) {
  for (const bool desk : {false, true}) {
    const Box zone{24, 400, 432, buttonsHeight(desk, 0)};
    const Box main = primaryCell(zone, desk);
    EXPECT_EQ(main.y + main.h, zone.y + zone.h) << desk;
  }
}

TEST(PomodoroLayout, ActionsShareOneRowInEqualWidths) {
  for (const bool desk : {false, true}) {
    for (int count = 1; count <= 3; ++count) {
      const Box zone{24, 400, 432, buttonsHeight(desk, count)};
      const Box first = actionCell(zone, desk, 0, count);
      const int expectedW = (432 - (count - 1) * kGap) / count;
      for (int i = 0; i < count; ++i) {
        const Box c = actionCell(zone, desk, i, count);
        EXPECT_EQ(c.w, expectedW) << desk << " " << count << " " << i;
        EXPECT_EQ(c.y, first.y);
        EXPECT_EQ(c.h, rowHeight(desk));
        if (i > 0) EXPECT_EQ(c.x, actionCell(zone, desk, i - 1, count).x + expectedW + kGap);
      }
      EXPECT_EQ(first.x, zone.x);
      if (count == 1) EXPECT_EQ(first.w, zone.w);
    }
  }
}

TEST(PomodoroLayout, EveryButtonSitsInTheZoneWithoutOverlap) {
  for (const bool desk : {false, true}) {
    for (int count = 1; count <= 3; ++count) {
      const Box zone{24, 400, 432, buttonsHeight(desk, count)};
      Box cells[4];
      cells[0] = primaryCell(zone, desk);
      for (int i = 0; i < count; ++i) cells[i + 1] = actionCell(zone, desk, i, count);
      const Box line = settingsLineCell(zone, desk);
      EXPECT_TRUE(inside(zone, line));
      for (int i = 0; i <= count; ++i) {
        EXPECT_TRUE(apart(line, cells[i])) << "line vs " << i;
        EXPECT_TRUE(inside(zone, cells[i])) << "desk " << desk << " count " << count << " cell " << i;
        EXPECT_GT(cells[i].w, 0);
        for (int j = i + 1; j <= count; ++j) EXPECT_TRUE(apart(cells[i], cells[j])) << i << " vs " << j;
      }
    }
  }
}

TEST(PomodoroLayout, HandheldStacksRingMetaAndButtons) {
  const Box body{24, 110, 432, 600};
  const int buttonsH = buttonsHeight(false, 3);
  const Layout l = compute(body, false, 56, buttonsH);
  EXPECT_TRUE(inside(body, l.ringArea));
  EXPECT_TRUE(inside(body, l.meta));
  EXPECT_TRUE(inside(body, l.buttons));
  EXPECT_TRUE(apart(l.ringArea, l.meta));
  EXPECT_TRUE(apart(l.meta, l.buttons));
  EXPECT_EQ(l.buttons.y + l.buttons.h, body.y + body.h);
  EXPECT_EQ(l.rule.w, 0);
}

TEST(PomodoroLayout, DeskPutsTheRingLeftAndTheButtonsRightOfARule) {
  const Box body{40, 100, 720, 300};
  const int buttonsH = buttonsHeight(true, 3);
  const Layout l = compute(body, true, 60, buttonsH);
  EXPECT_EQ(l.rule.w, kRuleWidth);
  EXPECT_EQ(l.rule.h, body.h);
  EXPECT_LE(l.ringArea.x + l.ringArea.w, l.rule.x);
  EXPECT_GE(l.meta.x, l.rule.x + l.rule.w);
  EXPECT_GE(l.buttons.x, l.rule.x + l.rule.w);
  EXPECT_TRUE(inside(body, l.ringArea));
  EXPECT_TRUE(inside(body, l.meta));
  EXPECT_TRUE(inside(body, l.buttons));
  EXPECT_TRUE(apart(l.meta, l.buttons));
}

TEST(PomodoroLayout, DeskRightColumnIsCentredInTheBody) {
  const Box body{0, 50, 800, 380};
  for (const int actionCount : {0, 1, 3}) {
    const int metaH = 60;
    const int buttonsH = buttonsHeight(true, actionCount);
    const Layout l = compute(body, true, metaH, buttonsH);
    const int topSpace = l.meta.y - body.y;
    const int bottomSpace = body.y + body.h - (l.buttons.y + l.buttons.h);
    EXPECT_GE(topSpace, 0);
    EXPECT_LE(std::abs(topSpace - bottomSpace), 1);
    EXPECT_EQ(l.buttons.y, l.meta.y + metaH + kMetaGap);
  }
}

TEST(PomodoroLayout, SettingsTextUsesTheFullFormWhenItFits) {
  EXPECT_EQ(settingsTextForm(200, 120, 200), SettingsTextForm::Full);
  EXPECT_EQ(settingsTextForm(200, 120, 300), SettingsTextForm::Full);
}

TEST(PomodoroLayout, SettingsTextFallsBackToTheShortForm) {
  EXPECT_EQ(settingsTextForm(200, 120, 199), SettingsTextForm::Short);
  EXPECT_EQ(settingsTextForm(200, 120, 120), SettingsTextForm::Short);
}

TEST(PomodoroLayout, SettingsTextIsClippedWhenEvenTheShortFormOverflows) {
  EXPECT_EQ(settingsTextForm(200, 120, 119), SettingsTextForm::Clip);
  EXPECT_EQ(settingsTextForm(200, 120, 0), SettingsTextForm::Clip);
}

TEST(PomodoroLayout, X3DeskStillFits) {
  const Box body{40, 100, 712, 330};
  const Layout l = compute(body, true, 60, buttonsHeight(true, 3));
  EXPECT_TRUE(inside(body, l.meta));
  EXPECT_TRUE(inside(body, l.buttons));
  EXPECT_GT(fitRing(l.ringArea, 26, kThickDesk).outerR, 80);
}
