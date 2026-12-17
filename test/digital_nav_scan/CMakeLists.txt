add_executable(DigitalNavScanTest
  DigitalNavScanTest.cpp
)

target_include_directories(DigitalNavScanTest PRIVATE
  ${REPO_ROOT}/lib/hal
)

target_link_libraries(DigitalNavScanTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DigitalNavScanTest)
