add_executable(HabitsTest
  HabitRulesTest.cpp
  HabitStreakTest.cpp
  TickLogTest.cpp
  HabitTickerTest.cpp
  HabitListTest.cpp
  HabitApiTest.cpp
  HabitDraftTest.cpp
  HabitWeekTest.cpp
  HabitCalendarViewTest.cpp
  LinkedCheckTest.cpp
  ${REPO_ROOT}/src/habits/HabitRules.cpp
  ${REPO_ROOT}/src/habits/HabitStreak.cpp
  ${REPO_ROOT}/src/habits/TickLog.cpp
  ${REPO_ROOT}/src/habits/HabitTicker.cpp
  ${REPO_ROOT}/src/habits/HabitList.cpp
  ${REPO_ROOT}/src/habits/HabitApi.cpp
  ${REPO_ROOT}/src/habits/HabitDraft.cpp
  ${REPO_ROOT}/src/habits/HabitWeek.cpp
  ${REPO_ROOT}/src/habits/HabitCalendarView.cpp
  ${REPO_ROOT}/src/habits/LinkedCheck.cpp
  ${REPO_ROOT}/src/reading/ReadingLog.cpp
  ${REPO_ROOT}/src/focus/FocusLog.cpp
  ${REPO_ROOT}/src/tasks/TaskRules.cpp
  ${REPO_ROOT}/src/day/Day.cpp
  ${REPO_ROOT}/src/records/RecordApi.cpp
  ${REPO_ROOT}/src/records/JsonLine.cpp
  ${REPO_ROOT}/src/records/Record.cpp
  ${REPO_ROOT}/src/records/RecordId.cpp
  ${REPO_ROOT}/src/records/EditableStore.cpp
  ${REPO_ROOT}/src/records/MonthlyLog.cpp
)

target_include_directories(HabitsTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/src/habits
  ${REPO_ROOT}/src/records
  ${REPO_ROOT}/test/records
  ${REPO_ROOT}/test/day
)

target_link_libraries(HabitsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(HabitsTest)
