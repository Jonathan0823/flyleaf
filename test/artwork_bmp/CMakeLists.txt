add_executable(ArtworkBmpTest ArtworkBmpTest.cpp
  ${REPO_ROOT}/lib/GfxRenderer/Bitmap.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BitmapHelpers.cpp
  ${REPO_ROOT}/lib/ImageOps/ImageOps.cpp)
target_include_directories(ArtworkBmpTest PRIVATE
  ${REPO_ROOT}/test/gif_support/stubs
  ${REPO_ROOT}/test/chapter_html_slim_parser/stubs
  ${REPO_ROOT}/lib/GfxRenderer
  ${REPO_ROOT}/lib/ImageOps
  ${REPO_ROOT}/lib/Memory)
target_compile_definitions(ArtworkBmpTest PRIVATE ARTWORK_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/golden_480x800.bmp"
  ARTWORK_FIXTURE_1BIT="${CMAKE_CURRENT_SOURCE_DIR}/golden_1bit_480x800.bmp")
target_link_libraries(ArtworkBmpTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ArtworkBmpTest)
