add_executable(CalendarTest
  MonthCalendarTest.cpp
  ${REPO_ROOT}/src/calendar/MonthCalendar.cpp
  ${REPO_ROOT}/src/tasks/TaskRules.cpp
)

target_include_directories(CalendarTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(CalendarTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(CalendarTest)
