add_executable(FallbackChainTest
  FallbackChainTest.cpp
)

target_include_directories(FallbackChainTest PRIVATE
  ${REPO_ROOT}/lib/GfxRenderer
)

target_link_libraries(FallbackChainTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FallbackChainTest)
