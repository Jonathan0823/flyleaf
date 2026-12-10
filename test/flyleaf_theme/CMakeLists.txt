add_executable(FlyleafThemeTest
  FlyleafThemeTest.cpp
  FlyleafArcTest.cpp
  FlyleafCardsTest.cpp
)

target_include_directories(FlyleafThemeTest PRIVATE
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/EpdFont
)

target_link_libraries(FlyleafThemeTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FlyleafThemeTest)
