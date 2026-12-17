add_executable(ImageOpsTest ImageOpsTest.cpp PanelGrayLevelsTest.cpp SpanWriterTest.cpp ImageCacheReplayTest.cpp ${REPO_ROOT}/lib/ImageOps/ImageOps.cpp)
target_include_directories(ImageOpsTest PRIVATE ${REPO_ROOT}/lib/ImageOps ${REPO_ROOT}/lib/GfxRenderer)
target_link_libraries(ImageOpsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ImageOpsTest)
