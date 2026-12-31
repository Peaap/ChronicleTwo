# Keep WAMR directory-wide compiler definitions away from game sources.
include(FetchContent)
FetchContent_Declare(ct_wamr
    URL https://codeload.github.com/wasm-micro-runtime/wasm-micro-runtime/tar.gz/refs/tags/WAMR-2.4.6
    URL_HASH SHA256=6a8de3f74671a72698b4bd61a96c1ce8966db077b2adad7b720757cfd9caff62
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SOURCE_SUBDIR no-automatic-project)
FetchContent_MakeAvailable(ct_wamr)
if(NOT EXISTS "${ct_wamr_SOURCE_DIR}/build-scripts/runtime_lib.cmake")
    message(FATAL_ERROR "Update CT_DEPS_ROOT/sources/ct_wamr from the pinned archive, or configure with -DCT_GEORAMOD_WASM=OFF")
endif()
add_subdirectory(runtime)
configure_file("${ct_wamr_SOURCE_DIR}/LICENSE" "${CMAKE_BINARY_DIR}/WAMR-LICENSE.txt" COPYONLY)
install(FILES "${CMAKE_BINARY_DIR}/WAMR-LICENSE.txt" DESTINATION share/licenses/chronicletwo)
add_library(ct_geora_wasm STATIC guest.cpp)
target_compile_features(ct_geora_wasm PRIVATE cxx_std_20)
target_include_directories(ct_geora_wasm PRIVATE ../include ../src)
target_link_libraries(ct_geora_wasm PRIVATE ct_wamr_runtime)
