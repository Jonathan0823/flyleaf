add_executable(SleepSelectionPolicyTest
  SleepSelectionPolicyTest.cpp
)

target_include_directories(SleepSelectionPolicyTest PRIVATE
  ${REPO_ROOT}/src/activities/boot_sleep
)

target_link_libraries(SleepSelectionPolicyTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SleepSelectionPolicyTest)
