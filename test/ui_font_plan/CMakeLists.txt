add_executable(UiFontPlanTest
  UiFontPlanTest.cpp
)

target_include_directories(UiFontPlanTest PRIVATE
  ${REPO_ROOT}/src/components
)

target_link_libraries(UiFontPlanTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(UiFontPlanTest)
