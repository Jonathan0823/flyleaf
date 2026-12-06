add_executable(FocusLogTest
  FocusLogTest.cpp
  ${REPO_ROOT}/src/focus/FocusLog.cpp
  ${REPO_ROOT}/src/records/JsonLine.cpp
  ${REPO_ROOT}/src/records/Record.cpp
  ${REPO_ROOT}/src/records/RecordId.cpp
  ${REPO_ROOT}/src/records/MonthlyLog.cpp
)

target_include_directories(FocusLogTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/src/focus
  ${REPO_ROOT}/src/records
  ${REPO_ROOT}/test/records
)

target_link_libraries(FocusLogTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FocusLogTest)
