add_executable(TtfVariantLruTest
  TtfVariantLruTest.cpp
)

target_include_directories(TtfVariantLruTest PRIVATE
  ${REPO_ROOT}/lib/EpdFont
)

target_link_libraries(TtfVariantLruTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TtfVariantLruTest)
