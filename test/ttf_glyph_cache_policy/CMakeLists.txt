add_executable(TtfGlyphCachePolicyTest
  TtfGlyphCachePolicyTest.cpp
)

target_include_directories(TtfGlyphCachePolicyTest PRIVATE
  ${REPO_ROOT}/lib/EpdFont
)

target_link_libraries(TtfGlyphCachePolicyTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TtfGlyphCachePolicyTest)
