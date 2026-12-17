add_executable(SleepSelectionPolicyTest
  SleepSelectionPolicyTest.cpp
)

target_include_directories(SleepSelectionPolicyTest PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs  # no-op Logging.h (real one needs Arduino)
  ${REPO_ROOT}/src/activities/boot_sleep
  ${REPO_ROOT}/lib/Memory
)

target_link_libraries(SleepSelectionPolicyTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(SleepSelectionPolicyTest)
