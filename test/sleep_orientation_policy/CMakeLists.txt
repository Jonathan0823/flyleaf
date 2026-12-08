add_executable(SleepOrientationPolicyTest
  SleepOrientationPolicyTest.cpp
)

target_include_directories(SleepOrientationPolicyTest PRIVATE
  ${REPO_ROOT}/src/power
)

target_link_libraries(SleepOrientationPolicyTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SleepOrientationPolicyTest)
