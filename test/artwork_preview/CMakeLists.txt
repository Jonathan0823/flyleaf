add_executable(ArtworkPreviewTest ArtworkPreviewTest.cpp
  ${REPO_ROOT}/src/util/ArtworkPreview.cpp
  ${REPO_ROOT}/lib/GfxRenderer/Bitmap.cpp
  ${REPO_ROOT}/lib/GfxRenderer/BitmapHelpers.cpp
  ${REPO_ROOT}/lib/ImageOps/ImageOps.cpp)
target_include_directories(ArtworkPreviewTest PRIVATE
  ${REPO_ROOT}/test/gif_support/stubs
  ${REPO_ROOT}/test/chapter_html_slim_parser/stubs
  ${REPO_ROOT}/src
  ${REPO_ROOT}/lib/GfxRenderer
  ${REPO_ROOT}/lib/ImageOps
  ${REPO_ROOT}/lib/Memory)
target_compile_definitions(ArtworkPreviewTest PRIVATE
  ARTWORK_FIXTURE="${REPO_ROOT}/test/artwork_bmp/golden_480x800.bmp")
target_link_libraries(ArtworkPreviewTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ArtworkPreviewTest)
