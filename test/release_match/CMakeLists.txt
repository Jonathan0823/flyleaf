add_executable(ReleaseMatchTest
  ReleaseMatchTest.cpp
  ${REPO_ROOT}/lib/ReleaseMatch/ReleaseMatch.cpp
)

target_include_directories(ReleaseMatchTest PRIVATE
  ${REPO_ROOT}/lib/ReleaseMatch
)

target_link_libraries(ReleaseMatchTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ReleaseMatchTest)
