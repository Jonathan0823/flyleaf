add_executable(StatsLayoutTest
  StatsLayoutTest.cpp
)

target_include_directories(StatsLayoutTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(StatsLayoutTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(StatsLayoutTest)
