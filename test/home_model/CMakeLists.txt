add_executable(HomeModelTest
  HomeModelTest.cpp
  HomeLayoutTest.cpp
  CoverFailureListTest.cpp
  CoverGridRedrawTest.cpp
  ${REPO_ROOT}/src/home/HomeModel.cpp
  ${REPO_ROOT}/src/home/HomeLayout.cpp
  ${REPO_ROOT}/src/home/CoverFailureList.cpp
)

target_include_directories(HomeModelTest PRIVATE
  ${REPO_ROOT}/src
)

target_link_libraries(HomeModelTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(HomeModelTest)
