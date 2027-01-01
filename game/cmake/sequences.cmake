# The native command tables for the game, generated from the command catalog.
set(CT_SEQUENCE_KINDS action effect monster event event_arg)
list(JOIN CT_SEQUENCE_KINDS "," ct_sequence_kinds)
set(CT_SEQUENCE_BINDINGS ${CMAKE_BINARY_DIR}/generated/luau/luau_bindings.cpp)
add_custom_command(OUTPUT ${CT_SEQUENCE_BINDINGS}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/luau/bindings.py
        ${CMAKE_SOURCE_DIR}/tools/luau/commands.json ${CT_SEQUENCE_BINDINGS} --kinds ${ct_sequence_kinds}
        --programs ${CMAKE_SOURCE_DIR}/tools/luau/programs.json
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/luau/bindings.py ${CMAKE_SOURCE_DIR}/tools/luau/commands.json
        ${CMAKE_SOURCE_DIR}/tools/luau/programs.json
    COMMENT "Generating the native command tables"
    VERBATIM)
target_sources(ct_port PRIVATE ${CT_SEQUENCE_BINDINGS})


set(seq_tool "${CMAKE_SOURCE_DIR}/tools/sequences")
set(seq_root "${CMAKE_SOURCE_DIR}/game/src/sequences")
set(seq_dir "${CMAKE_BINARY_DIR}/scripts")
if(CMAKE_CROSSCOMPILING)
    find_program(SEQ_HOST_CXX NAMES g++ clang++ NO_CMAKE_FIND_ROOT_PATH REQUIRED)
    set(importer "${CMAKE_BINARY_DIR}/sequence-compile")
    add_custom_command(OUTPUT "${importer}"
        COMMAND "${SEQ_HOST_CXX}" -std=c++20 -O2 "-I${CMAKE_SOURCE_DIR}/game/src"
          "${seq_tool}/convert.cpp" -o "${importer}"
        DEPENDS "${seq_tool}/convert.cpp" "${seq_tool}/flow.hpp" "${CMAKE_SOURCE_DIR}/game/src/sequence/program.hpp" VERBATIM)
else()
    add_executable(sequence-compile "${seq_tool}/convert.cpp")
    target_include_directories(sequence-compile PRIVATE "${CMAKE_SOURCE_DIR}/game/src")
    target_compile_features(sequence-compile PRIVATE cxx_std_20)
    set(importer $<TARGET_FILE:sequence-compile>)
endif()
file(GLOB_RECURSE authored CONFIGURE_DEPENDS "${seq_root}/*.flow")
set(outputs "")
foreach(path IN LISTS authored)
    file(RELATIVE_PATH relative "${seq_root}" "${path}")
    string(REGEX REPLACE "\\.flow$" ".seq" relative "${relative}")
    list(APPEND outputs "${seq_dir}/${relative}")
endforeach()
list(JOIN outputs "\n" sequence_list)
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/sequence-list.txt" CONTENT "${sequence_list}\n" @ONLY)
add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/sequence.stamp"
    BYPRODUCTS ${outputs} "${CMAKE_BINARY_DIR}/sequence-files.json"
    COMMAND "${Python3_EXECUTABLE}" "${seq_tool}/publish.py" "${importer}" "${seq_root}" "${CMAKE_BINARY_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_BINARY_DIR}/sequence.stamp"
    DEPENDS "${CMAKE_BINARY_DIR}/sequence-list.txt" "${seq_tool}/publish.py" ${authored} ${importer} "${CMAKE_CURRENT_LIST_FILE}" VERBATIM)
add_custom_target(ct_sequences DEPENDS "${CMAKE_BINARY_DIR}/sequence-files.json" "${CMAKE_BINARY_DIR}/sequence.stamp" ${outputs})
add_dependencies(darkchronicle ct_sequences)
install(DIRECTORY "${seq_dir}/" DESTINATION "${CMAKE_INSTALL_BINDIR}/scripts" FILES_MATCHING PATTERN "*.seq")
