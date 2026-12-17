add_executable(TtfKerningBudgetTest
  TtfKerningBudgetTest.cpp
)

target_include_directories(TtfKerningBudgetTest PRIVATE
  ${REPO_ROOT}/lib/EpdFont
)

target_link_libraries(TtfKerningBudgetTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TtfKerningBudgetTest)
