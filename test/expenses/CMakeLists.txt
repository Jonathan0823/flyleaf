add_executable(ExpensesTest
  ExpenseRulesTest.cpp
  ExpenseLogTest.cpp
  CategoryListTest.cpp
  AmountEntryTest.cpp
  ExpenseApiTest.cpp
  CategoryApiTest.cpp
  ExpenseCalendarTest.cpp
  ExpenseSummaryTest.cpp
  ExpensePagingTest.cpp
  CurrencyTest.cpp
  ${REPO_ROOT}/src/expenses/Currency.cpp
  ${REPO_ROOT}/src/expenses/ExpenseRules.cpp
  ${REPO_ROOT}/src/expenses/ExpenseLog.cpp
  ${REPO_ROOT}/src/expenses/CategoryList.cpp
  ${REPO_ROOT}/src/expenses/AmountEntry.cpp
  ${REPO_ROOT}/src/expenses/ExpenseApi.cpp
  ${REPO_ROOT}/src/expenses/CategoryApi.cpp
  ${REPO_ROOT}/src/expenses/ExpenseCalendar.cpp
  ${REPO_ROOT}/src/expenses/ExpenseSummary.cpp
  ${REPO_ROOT}/src/expenses/ExpensePaging.cpp
  ${REPO_ROOT}/src/records/RecordApi.cpp
  ${REPO_ROOT}/src/tasks/TaskRules.cpp
  ${REPO_ROOT}/src/records/JsonLine.cpp
  ${REPO_ROOT}/src/records/Record.cpp
  ${REPO_ROOT}/src/records/RecordId.cpp
  ${REPO_ROOT}/src/records/EditableStore.cpp
  ${REPO_ROOT}/src/records/MonthlyLog.cpp
)

target_include_directories(ExpensesTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/src/expenses
  ${REPO_ROOT}/src/records
  ${REPO_ROOT}/test/records
  ${REPO_ROOT}/lib/Memory
)

target_link_libraries(ExpensesTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ExpensesTest)
