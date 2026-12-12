add_executable(RecordsTest
  RecordsTest.cpp
  RecordListTest.cpp
  ${REPO_ROOT}/src/records/JsonLine.cpp
  ${REPO_ROOT}/src/records/Record.cpp
  ${REPO_ROOT}/src/records/RecordId.cpp
  ${REPO_ROOT}/src/records/EditableStore.cpp
  ${REPO_ROOT}/src/records/MonthlyLog.cpp
)

target_include_directories(RecordsTest PRIVATE
  ${REPO_ROOT}/src/records
)

target_link_libraries(RecordsTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(RecordsTest)
