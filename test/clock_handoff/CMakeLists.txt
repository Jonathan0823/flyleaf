add_executable(ClockHandoffTest
  ClockHandoffTest.cpp
)

target_include_directories(ClockHandoffTest PRIVATE
  ${REPO_ROOT}/lib/TrustedTime
)

target_link_libraries(ClockHandoffTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ClockHandoffTest)
