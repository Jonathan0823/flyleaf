add_executable(DeviceModeTest
  DeviceModeTest.cpp
  ${REPO_ROOT}/src/devicemode/DeviceMode.cpp
)

target_include_directories(DeviceModeTest PRIVATE
  ${REPO_ROOT}/src/devicemode
)

target_link_libraries(DeviceModeTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(DeviceModeTest)
