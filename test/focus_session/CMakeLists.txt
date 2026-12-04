add_executable(FocusSessionTest
  FocusSessionTest.cpp
  PomodoroSettingsTest.cpp
  ${REPO_ROOT}/src/focus/FocusSession.cpp
  ${REPO_ROOT}/src/focus/PomodoroSettings.cpp
)

target_include_directories(FocusSessionTest PRIVATE
  ${REPO_ROOT}/src/focus
)

target_link_libraries(FocusSessionTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(FocusSessionTest)
