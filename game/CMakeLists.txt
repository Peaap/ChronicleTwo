# The x64 port: native game sources built with clang as C++26 for the host.


if(NOT CMAKE_CXX_COMPILER)
    set(CMAKE_CXX_COMPILER clang++)
endif()
enable_language(CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|X86_64)$")
    message(FATAL_ERROR "Use an x64 Windows target with LLVM-MinGW. WSL2 hosts need the Windows cross-toolchain.")
endif()
include(${CMAKE_SOURCE_DIR}/tools/cmake/sanitizers.cmake)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(CT_BUILD_TESTS "Build darkchronicle_tests" ON)

set(KZ_ROOT ${CMAKE_SOURCE_DIR}/tools/kazarov)
if(NOT EXISTS ${KZ_ROOT}/include/kazarov/port.h)
    message(FATAL_ERROR "${KZ_ROOT} is empty: run git submodule update --init tools/kazarov")
endif()

# One version source is shared by the publisher and native runtime.
file(READ ${KZ_ROOT}/data_version.json KZ_DATA_VERSION_JSON)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${KZ_ROOT}/data_version.json)
string(JSON KZ_DATA_SCHEMA_VERSION GET "${KZ_DATA_VERSION_JSON}" schema_version)
string(JSON KZ_DATA_VERSION GET "${KZ_DATA_VERSION_JSON}" data_version)
if(NOT KZ_DATA_SCHEMA_VERSION EQUAL 1)
    message(FATAL_ERROR "Unsupported tools/kazarov/data_version.json schema")
endif()
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/generated/include/kazarov)
set(balance_file "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/balance-presets.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${balance_file}")
file(READ "${balance_file}" balance_presets)
# Bundle the first-party GeoraMod definitions so an install needs no writable mod folder.
file(GLOB official_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/official-mods/*/chronicle.gameplay.json")
foreach(manifest IN LISTS official_files)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
    get_filename_component(folder "${manifest}" DIRECTORY)
    get_filename_component(mod "${folder}" NAME)
    file(READ "${manifest}" rules)
    string(JSON balance_presets SET "${balance_presets}" "${mod}" "${rules}")
endforeach()
set(party_module "${CMAKE_CURRENT_SOURCE_DIR}/official-mods/expeditions/party.wasm")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${party_module}")
file(READ "${party_module}" party_hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," party_bytes "${party_hex}")
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/include/party_module.hpp"
    CONTENT "#pragma once\ninline constexpr unsigned char kPartyModule[] = {@party_bytes@};\n" @ONLY)
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/include/balance_presets.hpp"
    CONTENT "#pragma once\ninline constexpr char kBalancePresets[] = R\"balance(@balance_presets@)balance\";\n" @ONLY)
configure_file(${KZ_ROOT}/include/kazarov/data_version.hpp.in
    ${CMAKE_BINARY_DIR}/generated/include/kazarov/data_version.hpp @ONLY)

# An optional local icon pair overrides both the PE resource and SDL's window icon.
set(ICON_DIR "${CMAKE_SOURCE_DIR}/game/assets/icon")
file(GLOB local_icons CONFIGURE_DEPENDS "${ICON_DIR}/local/launcher.ico" "${ICON_DIR}/local/launcher-128.rgba")
set(ICON_RGBA "${ICON_DIR}/chronicletwo-128.rgba")
set(ICON_RC "${ICON_DIR}/chronicletwo.rc")
if(WIN32 AND EXISTS "${ICON_DIR}/local/launcher.ico" AND EXISTS "${ICON_DIR}/local/launcher-128.rgba")
    set(ICON_RGBA "${ICON_DIR}/local/launcher-128.rgba")
    file(SIZE "${ICON_RGBA}" icon_size)
    if(NOT icon_size EQUAL 65536)
        message(FATAL_ERROR "Expected 128x128 RGBA window icon")
    endif()
    set(ICON_RC "${CMAKE_BINARY_DIR}/generated/launcher.rc")
    file(CONFIGURE OUTPUT "${ICON_RC}" CONTENT "1 ICON \"${ICON_DIR}/local/launcher.ico\"\n")
    set_source_files_properties("${ICON_RC}" PROPERTIES OBJECT_DEPENDS "${ICON_DIR}/local/launcher.ico")
    set(KEEP_WINDOW_ICON ON)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${ICON_RGBA})
file(READ ${ICON_RGBA} icon_hex HEX)
string(REGEX REPLACE "(..)" "0x\\1," icon_bytes "${icon_hex}")
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/include/icon/chronicletwo.hpp
    CONTENT "#pragma once\n#include <cstdint>\ninline constexpr int kIconSize = 128;\ninline constexpr std::uint8_t kIconRgba[] = {${icon_bytes}};\n")

include(${KZ_ROOT}/cmake/KazarovPort.cmake)
if(NOT KZ_PORT_RAY_TRACING)
    add_compile_definitions(KZ_PORT_RASTER_ONLY)
    include(FetchContent)
    FetchContent_Declare(yoga
        URL https://codeload.github.com/facebook/yoga/tar.gz/refs/tags/v3.2.1
        URL_HASH SHA256=86b399ac31fd820d8ffa823c3fae31bb690b6fc45301b2a8a966c09b5a088b55
        SOURCE_SUBDIR yoga
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
    FetchContent_MakeAvailable(yoga)
    configure_file("${yoga_SOURCE_DIR}/LICENSE" "${CMAKE_BINARY_DIR}/Yoga-LICENSE.txt" COPYONLY)
endif()

option(CT_ENABLE_TRACY "Build Tracy support into the native port" ON)
if(CT_ENABLE_TRACY)
    include(FetchContent)
    FetchContent_Declare(tracy
        URL https://codeload.github.com/wolfpld/tracy/tar.gz/30997d5ca6bb632cc10807a1da8a6d3de0aeeb3c
        URL_HASH SHA256=e9d527343623435de954a72ad211a1ae4b205cb877d5cc81b8bd505aac0a2cde
        DOWNLOAD_EXTRACT_TIMESTAMP FALSE)
    set(TRACY_STATIC ON CACHE BOOL "" FORCE)
    set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
    set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)
    set(TRACY_ONLY_LOCALHOST ON CACHE BOOL "" FORCE)
    set(TRACY_NO_SAMPLING ON CACHE BOOL "" FORCE)
    set(TRACY_NO_CONTEXT_SWITCH ON CACHE BOOL "" FORCE)
    set(TRACY_NO_SYSTEM_TRACING ON CACHE BOOL "" FORCE)
    set(TRACY_NO_CRASH_HANDLER ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(tracy)
    # The game links the client; its SDK headers and libraries are not installed with the game.
    set_property(DIRECTORY ${tracy_SOURCE_DIR} PROPERTY EXCLUDE_FROM_ALL TRUE)
    configure_file(${tracy_SOURCE_DIR}/LICENSE ${CMAKE_BINARY_DIR}/Tracy-LICENSE.txt COPYONLY)
    set(KZ_PORT_TRACY ON CACHE BOOL "" FORCE)
else()
    set(KZ_PORT_TRACY OFF CACHE BOOL "" FORCE)
endif()

# Retail textures are converted offline; the native executable only loads PNG assets.
set(KZ_PORT_BUILD_TIM2 OFF CACHE BOOL "Build legacy TIM2 decoding into the native runtime" FORCE)

# All Clang diagnostics, except those about compatibility with C++ standards older than the one the port uses, and
# those that do not fit code that keeps retail's layouts, names, signatures and arithmetic.
set(CT_WARNINGS -Weverything
    -Wno-c++98-compat -Wno-c++98-compat-pedantic
    -Wno-pre-c++14-compat -Wno-pre-c++14-compat-pedantic -Wno-pre-c++17-compat -Wno-pre-c++17-compat-pedantic
    -Wno-pre-c++20-compat -Wno-pre-c++20-compat-pedantic -Wno-pre-c++23-compat -Wno-pre-c++23-compat-pedantic
    -Wno-pre-c++26-compat -Wno-pre-c++26-compat-pedantic
    # Retail structures keep their layout, anonymous members and non-virtual destructors.
    -Wno-padded -Wno-padded-bitfield -Wno-ms-bitfield-padding -Wno-nested-anon-types -Wno-gnu-anonymous-struct
    -Wno-non-virtual-dtor -Wno-delete-non-abstract-non-virtual-dtor -Wno-deprecated-copy-with-user-provided-copy
    -Wno-deprecated-copy -Wno-deprecated-copy-with-dtor -Wno-overloaded-virtual -Wno-weak-vtables
    # Retail names, char * string parameters, callback signatures and file-scope state.
    -Wno-reserved-identifier -Wno-writable-strings -Wno-unused-parameter -Wno-missing-prototypes
    -Wno-missing-variable-declarations -Wno-global-constructors -Wno-exit-time-destructors
    # Retail arithmetic converts implicitly and compares floats exactly.
    -Wno-sign-conversion -Wno-implicit-int-conversion -Wno-implicit-int-conversion-on-negation
    -Wno-implicit-int-float-conversion -Wno-implicit-float-conversion -Wno-float-conversion -Wno-shorten-64-to-32
    -Wno-double-promotion -Wno-float-equal
    # Style that clang-format and clang-tidy cover, or that retail control flow does not follow.
    -Wno-old-style-cast -Wno-cast-align -Wno-shadow-all -Wno-switch-default -Wno-switch-enum
    -Wno-covered-switch-default -Wno-missing-field-initializers -Wno-missing-designated-field-initializers
    -Wno-gnu-zero-variadic-macro-arguments -Wno-format-nonliteral -Wno-undefined-func-template -Wno-nrvo
    # Hardening and annotation suggestions: the safe-buffers programming model, lifetime and negative capabilities.
    -Wno-unsafe-buffer-usage -Wno-unsafe-buffer-usage-in-libc-call -Wno-unsafe-buffer-usage-in-container
    -Wno-unsafe-buffer-usage-in-format-attr-call -Wno-unsafe-buffer-usage-in-unique-ptr-array-access
    -Wno-lifetime-safety -Wno-lifetime-safety-suggestions -Wno-thread-safety-negative)

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(CT_WARNINGS -Wall -Wextra)
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
kz_port_host_library(ct_host)
set_property(SOURCE
    ${KZ_ROOT}/src/cpp/platform/arena.cpp
    ${KZ_ROOT}/src/cpp/platform/input.cpp
    ${KZ_ROOT}/src/cpp/platform/memory.cpp
    ${KZ_ROOT}/src/cpp/sce/eekernel_threads.cpp
    ${KZ_ROOT}/src/cpp/sce/libmc.cpp
    TARGET_DIRECTORY ct_host
    APPEND PROPERTY COMPILE_OPTIONS ${CT_WARNINGS})

# Native game sources and headers are tracked alongside the port. These files contain the
# effective host adaptations of the retail units and require no build-time PS2 source rewriting.
set(PORT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(PORT_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)
set(PORT_DEFINITIONS PORT PAL)
# Game units retain their arithmetic options independently of their domain directories.
set(NATIVE_SOURCES
    audio/ezbgm.cpp
    audio/ezmidi.cpp
    audio/scenesnd.cpp
    audio/snd_mngr.cpp
    audio/snd_seseq.cpp
    audio/sndviewlp.cpp
    audio/sound.cpp
    audio/wavetable.cpp
    input/cameracontrol.cpp
    input/gamepad.cpp
    input/padcontrol.cpp
    memory/mg_memory.cpp
    object/character/character.cpp
    object/character/charasetup.cpp
    object/character/charaviewlp.cpp
    object/character/dynamicanime.cpp
    object/character/mdslist.cpp
    object/character/photo.cpp
    object/character/visualmotion.cpp
    object/core/intersection.cpp
    object/core/object.cpp
    object/dun/actionchara.cpp
    object/dun/automap.cpp
    object/dun/collision.cpp
    object/dun/colprim.cpp
    object/dun/dng_debug.cpp
    object/dun/dng_effect.cpp
    object/dun/dng_event.cpp
    object/dun/dng_hud.cpp
    object/dun/dng_main.cpp
    object/dun/dng_object.cpp
    object/dun/dng_status.cpp
    object/dun/dngfloor.cpp
    object/dun/dngmenu.cpp
    object/dun/monster.cpp
    object/dun/occlusion.cpp
    object/dun/savedatadungeon.cpp
    object/dun/sphida.cpp
    object/dun/swordeffect.cpp
    object/event/event.cpp
    object/event/event_func.cpp
    object/event/eventedit.cpp
    object/event/eventsprite.cpp
    object/event/quest.cpp
    object/event/scene.cpp
    object/event/sceneevent.cpp
    object/event/sceneload.cpp
    object/event/sceneseq.cpp
    object/menu/drawwin.cpp
    object/menu/font.cpp
    object/menu/gaiji.cpp
    object/menu/helpmes.cpp
    object/menu/inventmn.cpp
    object/menu/menuaqua.cpp
    object/menu/menucapt.cpp
    object/menu/menuchr.cpp
    object/menu/menucls1.cpp
    object/menu/menucommon.cpp
    object/menu/menudraw.cpp
    object/menu/menumain.cpp
    object/menu/menumap.cpp
    object/menu/menuop.cpp
    object/menu/menushop.cpp
    object/menu/menusys.cpp
    object/menu/menusystemdata.cpp
    object/menu/nameregi.cpp
    object/menu/nd_meswin.cpp
    object/menu/nowload.cpp
    object/menu/prespr.cpp
    object/menu/sysmes.cpp
    object/menu/title.cpp
    object/subgame/fishing.cpp
    object/subgame/fishingobj.cpp
    object/subgame/gyorace.cpp
    object/subgame/gyoracesim.cpp
    object/subgame/subgame.cpp
    object/world/data_packets.cpp
    object/world/editanalyze.cpp
    object/world/editcoll.cpp
    object/world/editctrl.cpp
    object/world/editdata.cpp
    object/world/editdebug.cpp
    object/world/editeff.cpp
    object/world/editevent.cpp
    object/world/editexception.cpp
    object/world/editinfo.cpp
    object/world/editloop.cpp
    object/world/editmap.cpp
    object/world/editmap2.cpp
    object/world/editmapeffect.cpp
    object/world/editmenu.cpp
    object/world/editmode.cpp
    object/world/editparts.cpp
    object/world/editriver.cpp
    object/world/map.cpp
    object/world/mapinfo.cpp
    object/world/mapjump.cpp
    object/world/mapload.cpp
    object/world/mapparts.cpp
    object/world/mapselect.cpp
    object/world/mapsky.cpp
    object/world/mapviewlp.cpp
    object/world/npccfg.cpp
    object/world/pbuggy.cpp
    object/world/pot.cpp
    object/world/scenevillager.cpp
    object/world/villagermngr.cpp
    object/world/vlgr_info.cpp
    object/world/water.cpp
    platform/crandom.cpp
    platform/dataread.cpp
    platform/dbg_font.cpp
    platform/filesocket.cpp
    platform/frame_timing.cpp
    platform/gamedata.cpp
    platform/gameutil.cpp
    platform/hddinstall.cpp
    platform/main.cpp
    platform/mainloop.cpp
    platform/mainloop3.cpp
    platform/memcard.cpp
    platform/savedata.cpp
    platform/userdata.cpp
    render/maintex.cpp
    render/mg_camera.cpp
    render/mg_dataset.cpp
    render/mg_drawenv.cpp
    render/mg_drawprim.cpp
    render/mg_frame.cpp
    render/mg_math.cpp
    render/mg_shadow.cpp
    render/mg_sprite.cpp
    render/mg_tanime.cpp
    render/mg_texture.cpp
    render/mg_visual.cpp
    render/mglib.cpp
    render/outline.cpp
    render/screeneffect.cpp
    render/texviewlp.cpp
    script/actscript.cpp
    script/effect.cpp
    script/effectlist.cpp
    script/effscript.cpp
    script/funcpoint.cpp
    script/runscript.cpp
    script/runscript_opcodes.cpp
    script/scriptinterpreter.cpp
    storage/album.cpp
    storage/password.cpp
    video/convviewlp.cpp
    video/movie.cpp
    video/movieviewlp.cpp
)
list(TRANSFORM NATIVE_SOURCES PREPEND "${PORT_DIR}/")
file(GLOB_RECURSE PORT_SOURCES CONFIGURE_DEPENDS ${PORT_DIR}/*.cpp)
list(FILTER PORT_SOURCES EXCLUDE REGEX "/tests/")
list(REMOVE_ITEM PORT_SOURCES ${NATIVE_SOURCES})


# Some retail units use declarations supplied by a per-unit native compatibility header.
file(GLOB NATIVE_COMPATIBILITY_HEADERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/include/stubs/*.hpp)
foreach(source IN LISTS NATIVE_SOURCES)
    get_filename_component(unit ${source} NAME_WE)
    set(stub ${CMAKE_CURRENT_SOURCE_DIR}/include/stubs/${unit}.hpp)
    if(stub IN_LIST NATIVE_COMPATIBILITY_HEADERS)
        set_property(SOURCE ${source} APPEND PROPERTY COMPILE_OPTIONS -include ${stub})
    endif()
endforeach()

# Apply the native warning policy uniformly to game code, adapters and tests.
add_library(ct_options INTERFACE)
# Share the launcher and packager history with offline Home.
set(ct_releases "${CMAKE_SOURCE_DIR}/tools/windows/Updater/releases.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ct_releases}")
file(READ "${ct_releases}" CT_RELEASE_HISTORY)
string(JSON CT_RELEASE_VERSION GET "${CT_RELEASE_HISTORY}" 0 version)
configure_file(cmake/home_releases.hpp.in "${CMAKE_BINARY_DIR}/generated/include/home_releases.hpp" @ONLY)
target_compile_definitions(ct_options INTERFACE ${PORT_DEFINITIONS})
target_include_directories(ct_options INTERFACE
    ${CMAKE_BINARY_DIR}/generated/include ${CMAKE_SOURCE_DIR}/game/include
    ${PORT_INCLUDE_DIR}/sce)
target_include_directories(ct_options SYSTEM INTERFACE ${KZ_ROOT}/include)
target_compile_options(ct_options INTERFACE
    "SHELL:-include \"${CMAKE_SOURCE_DIR}/game/include/port.h\""
    -ffunction-sections -fdata-sections ${CT_WARNINGS})
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(ct_options INTERFACE -fms-extensions -fcomment-block-commands=mangled,address,size,unknownret)
endif()
# arm64 clang fuses a*b+c into one rounding by default and x86-64 has no FMA in its baseline; off
# everywhere so the game's arithmetic rounds the same on both.
target_compile_options(ct_options INTERFACE -ffp-contract=off)

if(WIN32 AND (NOT MINGW OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
    message(FATAL_ERROR "The Windows build requires clang/llvm-mingw")
endif()

add_library(ct_native OBJECT ${NATIVE_SOURCES})
target_link_libraries(ct_native PRIVATE ct_options SDL3::SDL3 kz::vulkan nlohmann_json::nlohmann_json kz_port_headers fastgltf::fastgltf)
target_include_directories(ct_native PRIVATE ${PORT_DIR})

# Retained game arithmetic and type punning still rely on signed wrapping and relaxed aliasing.
# Keep zero initialization until the remaining source paths have explicit initialization.
target_compile_options(ct_native PRIVATE -ftrivial-auto-var-init=zero -fno-strict-aliasing -fwrapv)

set(PORT_LIB_SOURCES ${PORT_SOURCES})
list(FILTER PORT_LIB_SOURCES EXCLUDE REGEX "/tests/|/main\\.cpp$")

kz_port_sce_sources(CT_SCE_SOURCES LIBS libvu0 libpad libmc sifdev sifrpc eekernel libcdvd libgraph libdma libpkt
    eekernel_threads libdev libmpeg libsdr modmsin sifdma)
# Linking kazarov_bridge orders every compile of a target after the whole Cargo build, which generates the
# bridge header. Only the sources that include that header go in ct_port_bridge, so the rest of game/src
# compiles alongside Cargo instead of waiting for it.
set(PORT_BRIDGE_SOURCES "")
foreach(source IN LISTS PORT_LIB_SOURCES)
    file(STRINGS ${source} bridge_include REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"](kazarov_bridge/|rust/cxx\\.h)" LIMIT_COUNT 1)
    if(bridge_include)
        list(APPEND PORT_BRIDGE_SOURCES ${source})
    endif()
endforeach()
if(PORT_BRIDGE_SOURCES)
    list(REMOVE_ITEM PORT_LIB_SOURCES ${PORT_BRIDGE_SOURCES})
endif()

find_path(CT_STB_IMAGE_INCLUDE_DIR stb_image.h
    PATHS ${KZ_PORT_VENDOR_DIRS} ${CMAKE_BINARY_DIR}/kz_port/vendor NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
add_library(ct_port OBJECT ${PORT_LIB_SOURCES} ${CT_SCE_SOURCES})
if(TARGET yogacore)
    target_link_libraries(ct_port PRIVATE yogacore)
endif()
add_library(ct_port_bridge OBJECT ${PORT_BRIDGE_SOURCES})
# SDK implementations are dependencies even when they are linked into the port object target.
set_property(SOURCE ${CT_SCE_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -w)
    target_link_libraries(ct_port_bridge PRIVATE kazarov_bridge)
foreach(target IN ITEMS ct_port ct_port_bridge)
    target_link_libraries(${target} PRIVATE ct_options SDL3::SDL3 kz::vulkan nlohmann_json::nlohmann_json kz_port_headers fastgltf::fastgltf)
    # Datapack PNGs use the host's decoder with ordinary PNG colour formats.
    target_include_directories(${target} PRIVATE ${PORT_DIR})
    target_include_directories(${target} SYSTEM PRIVATE ${CT_STB_IMAGE_INCLUDE_DIR})
endforeach()
# Single-header dependencies also provide implementations compiled by the host library.
target_include_directories(ct_host SYSTEM PRIVATE ${CT_STB_IMAGE_INCLUDE_DIR} ${KZ_PORT_VENDOR_DIRS})
target_compile_options(ct_host PRIVATE -w)
if(CT_ENABLE_TRACY)
    foreach(target IN ITEMS ct_port ct_port_bridge)
        target_link_libraries(${target} PRIVATE Tracy::TracyClient)
        target_compile_definitions(${target} PRIVATE CT_ENABLE_TRACY)
    endforeach()
endif()

# Opt in for faster replay and test runs while retaining Debug's symbols. Keep the usual
# unoptimised Debug build available for stepping through every local and statement.
# PRIVATE options leave the test sources and GoogleTest at their normal Debug settings.
option(CT_DEBUG_OPT "Optimise game and host code with -Og in Debug builds" OFF)
if(CT_DEBUG_OPT)
    foreach(target IN ITEMS ct_native ct_port ct_port_bridge ct_host)
        target_compile_options(${target} PRIVATE $<$<CONFIG:Debug>:-Og>)
    endforeach()
endif()

# Shared by the game and its tests. The native game sources and host code are linked into
# a position-independent executable; pointer-width conversions are handled in port code.
    set(CT_LINK_OPTIONS -fuse-ld=lld -Wl,--gc-sections -Wl,--error-limit=0)

option(CT_GEORAMOD_WASM "Support explicitly approved GeoraMod WebAssembly modules" ON)
if(CT_GEORAMOD_WASM)
    add_subdirectory(wasm)
    set_property(SOURCE ${PORT_DIR}/platform/native_plugins.cpp ${PORT_DIR}/platform/party_policy.cpp APPEND PROPERTY COMPILE_DEFINITIONS CT_GEORAMOD_WASM)
endif()

function(ct_link_game target)
    if(CT_GEORAMOD_WASM)
        target_link_libraries(${target} PRIVATE ct_geora_wasm)
    endif()
    if(TARGET yogacore)
        target_link_libraries(${target} PRIVATE yogacore)
    endif()
    target_sources(${target} PRIVATE $<TARGET_OBJECTS:ct_port> $<TARGET_OBJECTS:ct_port_bridge> $<TARGET_OBJECTS:ct_host> $<TARGET_OBJECTS:ct_native>)
    target_link_libraries(${target} PRIVATE ct_options kz_port_headers SDL3::SDL3 kz::vulkan fastgltf::fastgltf)
    if(KZ_PORT_NRD AND KZ_PORT_RAY_TRACING)
        target_link_libraries(${target} PRIVATE NRD)
    endif()
        target_link_libraries(${target} PRIVATE kazarov_bridge kazarov_core)
    if(CT_ENABLE_TRACY)
        target_link_libraries(${target} PRIVATE Tracy::TracyClient)
        target_compile_definitions(${target} PRIVATE CT_ENABLE_TRACY)
    endif()
    target_include_directories(${target} PRIVATE ${PORT_DIR})
    target_link_options(${target} PRIVATE ${CT_LINK_OPTIONS})
        # The Rust host UI uses Windows input, theme, OpenGL and desktop-composition APIs.
        target_link_libraries(${target} PRIVATE imm32 uxtheme opengl32 dwmapi gdi32 comdlg32 mfuuid ole32 dxgi psapi bcrypt)
endfunction()

add_executable(darkchronicle ${PORT_DIR}/main.cpp)
# The importer embeds digests of the generated gameplay documents shipped with this build.
add_dependencies(darkchronicle dc2data)
set_target_properties(darkchronicle PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
ct_link_game(darkchronicle)
    set(CT_WINDOWS_EXECUTABLE_NAME "darkchronicle" CACHE STRING "Output name for the Windows game executable")
    set_target_properties(darkchronicle PROPERTIES OUTPUT_NAME "${CT_WINDOWS_EXECUTABLE_NAME}")
    target_link_options(darkchronicle PRIVATE -municode)
    enable_language(RC)
    target_sources(darkchronicle PRIVATE "${ICON_RC}")
    if(KEEP_WINDOW_ICON)
        target_compile_definitions(darkchronicle PRIVATE CT_KEEP_WINDOW_ICON)
    endif()

include(GNUInstallDirs)
# Docker reads the same URL and hash to prepare offline Windows and WSL builds.
include(FetchContent)
FetchContent_Declare(ct_openal
    URL https://openal-soft.org/openal-binaries/openal-soft-1.25.2-bin.zip
    URL_HASH SHA256=67a0c4b800bd860c93c04f38caf8cbe4875f9c84700ac430efc451f70e265434
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(ct_openal)
set_source_files_properties(src/audio/openal.cpp PROPERTIES INCLUDE_DIRECTORIES "${ct_openal_SOURCE_DIR}/include")
configure_file("${ct_openal_SOURCE_DIR}/bin/Win64/soft_oal.dll" "${CMAKE_BINARY_DIR}/soft_oal.dll" COPYONLY)
configure_file("${ct_openal_SOURCE_DIR}/COPYING" "${CMAKE_BINARY_DIR}/OpenAL-Soft-LICENSE.txt" COPYONLY)
configure_file("${ct_openal_SOURCE_DIR}/LICENSE-pffft" "${CMAKE_BINARY_DIR}/PFFFT-LICENSE.txt" COPYONLY)
install(FILES "${CMAKE_BINARY_DIR}/soft_oal.dll" "${CMAKE_BINARY_DIR}/OpenAL-Soft-LICENSE.txt"
    "${CMAKE_BINARY_DIR}/PFFFT-LICENSE.txt" DESTINATION ${CMAKE_INSTALL_BINDIR})
if(TARGET yogacore)
    install(FILES "${yoga_SOURCE_DIR}/LICENSE" DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/chronicletwo RENAME Yoga-LICENSE)
endif()
install(TARGETS darkchronicle RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} BUNDLE DESTINATION .)
# Local, optional SDK. Track provisioning changes even in an existing Ninja build.
set(discord_dir "${CMAKE_CURRENT_SOURCE_DIR}/local-discord")
file(GLOB discord_header CONFIGURE_DEPENDS "${discord_dir}/cdiscord.h")
if(discord_header)
    set_source_files_properties(src/platform/discord_presence.cpp
        PROPERTIES COMPILE_DEFINITIONS CT_DISCORD_SDK=1)
    configure_file("${discord_dir}/discord_partner_sdk.dll" "${CMAKE_BINARY_DIR}/discord_partner_sdk.dll" COPYONLY)
    configure_file("${discord_dir}/License-Notices.txt" "${CMAKE_BINARY_DIR}/Discord-LICENSE.txt" COPYONLY)
    install(FILES "${CMAKE_BINARY_DIR}/discord_partner_sdk.dll" "${CMAKE_BINARY_DIR}/Discord-LICENSE.txt"
        DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(CT_ENABLE_TRACY)
    install(FILES ${CMAKE_BINARY_DIR}/Tracy-LICENSE.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/chronicletwo)
endif()

# Assets copied beside the executable: the button symbols (docs/GLYPHS.md), the art of TheMoonPeople/Chronicle's
# port/glyphs, to glyphs/; and the text fonts (docs/PC.md "Message font"), with their licences and the notice of what
# was changed, to fonts/. The ray GI area tuning ships in rtgi/.
# Each copy is a declared output, so an up-to-date build runs nothing and a deleted copy is restored.
set(ct_asset_dirs glyphs fonts notifications)
if(KZ_PORT_RAY_TRACING)
    list(APPEND ct_asset_dirs rtgi)
else()
    list(APPEND ct_asset_dirs ui)
endif()
foreach(asset_dir IN LISTS ct_asset_dirs)
    file(GLOB asset_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/${asset_dir}/*)
    set(asset_copies "")
    foreach(asset IN LISTS asset_sources)
        get_filename_component(asset_name ${asset} NAME)
        set(asset_copy ${CMAKE_BINARY_DIR}/${asset_dir}/${asset_name})
        add_custom_command(OUTPUT ${asset_copy}
            COMMAND ${CMAKE_COMMAND} -E copy ${asset} ${asset_copy}
            DEPENDS ${asset}
            COMMENT "Copying ${asset_dir}/${asset_name}"
            VERBATIM)
        list(APPEND asset_copies ${asset_copy})
    endforeach()
    add_custom_target(ct_${asset_dir} DEPENDS ${asset_copies})
    add_dependencies(darkchronicle ct_${asset_dir})
    install(DIRECTORY assets/${asset_dir}/ DESTINATION ${CMAKE_INSTALL_BINDIR}/${asset_dir})
endforeach()

if(CT_BUILD_TESTS)
    add_subdirectory(src/tests)
endif()

file(GLOB ct_stream_cmake CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/cmake/*.cmake)
foreach(f IN LISTS ct_stream_cmake)
    include(${f})
endforeach()

# Third-party projects build without warnings, and their headers are system headers to the port's sources.
function(ct_quiet_dependency_directory directory)
    get_property(targets DIRECTORY ${directory} PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS targets)
        get_target_property(type ${target} TYPE)
        if(type STREQUAL "UTILITY")
            continue()
        endif()
        set_property(TARGET ${target} PROPERTY SYSTEM TRUE)
        if(NOT type STREQUAL "INTERFACE_LIBRARY")
            target_compile_options(${target} PRIVATE -w)
        endif()
    endforeach()
    get_property(subdirectories DIRECTORY ${directory} PROPERTY SUBDIRECTORIES)
    foreach(subdirectory IN LISTS subdirectories)
        ct_quiet_dependency_directory(${subdirectory})
    endforeach()
endfunction()
foreach(dependency IN ITEMS cpptrace fastgltf googletest libdwarf luau nlohmann_json quill simdjson tracy)
    FetchContent_GetProperties(${dependency})
    # Installed packages have no FetchContent source directory.
    if(${dependency}_POPULATED AND IS_DIRECTORY "${${dependency}_SOURCE_DIR}")
        ct_quiet_dependency_directory("${${dependency}_SOURCE_DIR}")
    endif()
endforeach()
# SDL's package marks its headers as non-system.
if(TARGET SDL3::Headers)
    set_property(TARGET SDL3::Headers PROPERTY SYSTEM TRUE)
endif()

    include(${KZ_ROOT}/cmake/KazarovWindowsRuntime.cmake)
    kz_windows_runtime(darkchronicle INSTALL STREAMLINE EXECUTABLES dc2data)
    kz_windows_runtime(dc2data)
    if(TARGET dc2data_bridge_test)
        kz_windows_runtime(dc2data_bridge_test)
    endif()
    if(TARGET darkchronicle_tests)
        kz_windows_runtime(darkchronicle_tests STREAMLINE)
    endif()
