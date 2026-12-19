add_executable(TasksTest
  TaskRulesTest.cpp
  RepeatRuleTest.cpp
  TaskListTest.cpp
  TaskApiTest.cpp
  DueDateFormatTest.cpp
  ClockTextTest.cpp
  PlannerStatsTest.cpp
  TaskLedgerTest.cpp
  TaskTickNoticeTest.cpp
  ${REPO_ROOT}/src/tasks/TaskApi.cpp
  ${REPO_ROOT}/src/tasks/DueDateFormat.cpp
  ${REPO_ROOT}/src/util/ClockText.cpp
  ${REPO_ROOT}/src/tasks/PlannerStats.cpp
  ${REPO_ROOT}/src/tasks/TaskLedger.cpp
  ${REPO_ROOT}/src/tasks/TaskTickNotice.cpp
  ${REPO_ROOT}/src/records/RecordApi.cpp
  ${REPO_ROOT}/src/tasks/TaskRules.cpp
  ${REPO_ROOT}/src/tasks/TaskList.cpp
  ${REPO_ROOT}/src/records/JsonLine.cpp
  ${REPO_ROOT}/src/records/Record.cpp
  ${REPO_ROOT}/src/records/RecordId.cpp
  ${REPO_ROOT}/src/records/EditableStore.cpp
)

target_include_directories(TasksTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/src/tasks
  ${REPO_ROOT}/src/records
  ${REPO_ROOT}/test/records
)

target_link_libraries(TasksTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TasksTest)
