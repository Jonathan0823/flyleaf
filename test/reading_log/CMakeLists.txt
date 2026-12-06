add_executable(ReadingLogTest
  ReadingLogTest.cpp
  ${REPO_ROOT}/src/reading/ReadingLog.cpp
  ${REPO_ROOT}/src/records/JsonLine.cpp
  ${REPO_ROOT}/src/records/Record.cpp
  ${REPO_ROOT}/src/records/RecordId.cpp
  ${REPO_ROOT}/src/records/MonthlyLog.cpp
)

target_include_directories(ReadingLogTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/src/records
  ${REPO_ROOT}/test/records
)

target_link_libraries(ReadingLogTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ReadingLogTest)
