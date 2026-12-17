add_executable(TouchEdgeLatchTest
  TouchEdgeLatchTest.cpp
)

target_include_directories(TouchEdgeLatchTest PRIVATE
  ${REPO_ROOT}/lib/hal
)

target_link_libraries(TouchEdgeLatchTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(TouchEdgeLatchTest)
