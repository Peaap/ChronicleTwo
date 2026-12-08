# dc2data is a thin CLI over the Rust extractor and converter.
include(${CMAKE_CURRENT_SOURCE_DIR}/../kazarov/cmake/KazarovRust.cmake)

# Direct CMake builds and scripted builds must resolve crates from the same registry paths.
set(CT_WINDOWS_CARGO_HOME "" CACHE PATH "Cargo registry/cache for native Windows builds")
if(WIN32 AND CT_WINDOWS_CARGO_HOME)
    corrosion_set_env_vars(kazarov_core "CARGO_HOME=${CT_WINDOWS_CARGO_HOME}")
endif()

# Corrosion 0.6.1 supports choosing the imported archive's output directory. Reuse Cargo's
# single-config artifact directly, avoiding a full archive comparison after every freshness check.
get_target_property(ct_cargo_profile kazarov_core INTERFACE_CORROSION_CARGO_PROFILE)
if(WIN32 AND CMAKE_GENERATOR STREQUAL "Ninja" AND NOT ct_cargo_profile)
    get_filename_component(ct_workspace ${KZ_RUST_MANIFEST} DIRECTORY)
    get_filename_component(ct_workspace ${ct_workspace} NAME)
    string(SHA1 ct_workspace_hash "${KZ_RUST_MANIFEST}")
    string(SUBSTRING "${ct_workspace_hash}" 0 5 ct_workspace_hash)
    set(ct_cargo_profile release)
    if(NOT CMAKE_BUILD_TYPE OR CMAKE_BUILD_TYPE STREQUAL "Debug")
        set(ct_cargo_profile debug)
    endif()
    set_property(TARGET kazarov_core PROPERTY ARCHIVE_OUTPUT_DIRECTORY
        "${CMAKE_BINARY_DIR}/cargo/${ct_workspace}_${ct_workspace_hash}/${Rust_CARGO_TARGET}/${ct_cargo_profile}")
    # The launcher runs on the build host, so only native Windows builds use it, not
    # cross builds from Linux (where WIN32 and MINGW describe the target).
    if(CMAKE_HOST_WIN32 AND MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        # Corrosion invokes Cargo on every build. Gate the locked library invocation
        # with Cargo's dependency file and keep passing through other Cargo commands.
        # A compiled launcher replaces a batch wrapper, which fails in folders with spaces.
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        file(TO_CMAKE_PATH "${Python3_EXECUTABLE}" ct_freshness_python)
        file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cargo-freshness.py" ct_freshness_script)
        file(TO_CMAKE_PATH "${_CORROSION_CARGO}" ct_freshness_cargo)
        configure_file(cargo-freshness-paths.h.in cargo-freshness-paths.h @ONLY)
        add_executable(ct_cargo_freshness ${CMAKE_CURRENT_SOURCE_DIR}/cargo-freshness-launcher.cpp)
        target_include_directories(ct_cargo_freshness PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
        target_compile_options(ct_cargo_freshness PRIVATE -fno-exceptions -fno-rtti)
        set_target_properties(ct_cargo_freshness PROPERTIES OUTPUT_NAME cargo-freshness
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
        set_property(TARGET kazarov_core PROPERTY INTERFACE_CORROSION_CARGO
            "${CMAKE_CURRENT_BINARY_DIR}/cargo-freshness${CMAKE_EXECUTABLE_SUFFIX}")
        add_dependencies(_cargo-build_kazarov_core ct_cargo_freshness)
        # Corrosion's clean target runs the same override.
        if(TARGET cargo-clean_kazarov_core)
            add_dependencies(cargo-clean_kazarov_core ct_cargo_freshness)
        endif()
    endif()
endif()

add_executable(dc2data ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)
install(TARGETS dc2data RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
target_link_libraries(dc2data PRIVATE kazarov_bridge kazarov_core)
set_target_properties(dc2data PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON)
target_compile_options(dc2data PRIVATE -Weverything)

if(CT_BUILD_TESTS)
    add_executable(dc2data_bridge_test ${CMAKE_CURRENT_SOURCE_DIR}/bridge_test.cpp)
    target_link_libraries(dc2data_bridge_test PRIVATE kazarov_bridge kazarov_core)
    target_compile_options(dc2data_bridge_test PRIVATE -Weverything)
    set_target_properties(dc2data_bridge_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
        CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON)
    add_test(NAME dc2data_bridge COMMAND dc2data_bridge_test)
endif()

if(WIN32)
    include(${CMAKE_CURRENT_SOURCE_DIR}/../kazarov/cmake/KazarovWindowsRuntime.cmake)
    kz_windows_runtime_post_build(dc2data)
    if(TARGET dc2data_bridge_test)
        kz_windows_runtime_post_build(dc2data_bridge_test)
    endif()
    # Rust archive/PNG conversion can have deep call paths; the MinGW default is 1 MiB.
    # Heap-backed I/O buffers remain necessary, but allow ordinary converter frames headroom.
    target_link_options(dc2data PRIVATE -municode -Wl,--stack,16777216)
    if(TARGET dc2data_bridge_test)
        target_link_options(dc2data_bridge_test PRIVATE -Wl,--stack,16777216)
    endif()
endif()
