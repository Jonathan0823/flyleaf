add_executable(FlyleafThemeTest
  FlyleafThemeTest.cpp
  FlyleafArcTest.cpp
  FlyleafStatCardsTest.cpp
)

target_include_directories(FlyleafThemeTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(FlyleafThemeTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FlyleafThemeTest)
