add_executable(PrewarmPlannerTest
  PrewarmPlannerTest.cpp
)

target_include_directories(PrewarmPlannerTest PRIVATE
  ${REPO_ROOT}/src/activities/reader
)

target_link_libraries(PrewarmPlannerTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(PrewarmPlannerTest)
