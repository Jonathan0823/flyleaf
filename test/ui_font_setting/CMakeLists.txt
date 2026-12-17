add_executable(UiFontSettingTest
  UiFontSettingTest.cpp
)

target_include_directories(UiFontSettingTest PRIVATE
  ${REPO_ROOT}/src/components
)

target_link_libraries(UiFontSettingTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(UiFontSettingTest)
