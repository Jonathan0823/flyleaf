add_executable(FileTransferLayoutTest
  FileTransferLayoutTest.cpp
)

target_include_directories(FileTransferLayoutTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(FileTransferLayoutTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FileTransferLayoutTest)
