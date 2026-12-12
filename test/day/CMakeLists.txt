add_executable(DayTest
  DayTest.cpp
  ${REPO_ROOT}/src/day/Day.cpp
  ${REPO_ROOT}/src/tasks/TaskRules.cpp
  ${REPO_ROOT}/src/records/JsonLine.cpp
  ${REPO_ROOT}/src/records/Record.cpp
  ${REPO_ROOT}/src/records/RecordId.cpp
)

target_include_directories(DayTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(DayTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DayTest)
