add_executable(CuePatternTest
  CuePatternTest.cpp
)

target_include_directories(CuePatternTest PRIVATE
  ${REPO_ROOT}/lib/hal
)

target_link_libraries(CuePatternTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(CuePatternTest)
