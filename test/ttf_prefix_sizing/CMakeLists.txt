add_executable(TtfPrefixSizingTest
  TtfPrefixSizingTest.cpp
)

target_include_directories(TtfPrefixSizingTest PRIVATE
  ${REPO_ROOT}/lib/EpdFont
)

target_link_libraries(TtfPrefixSizingTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TtfPrefixSizingTest)
