set(VECTOR_SCRATCH_PROBES ${CMAKE_CURRENT_BINARY_DIR}/vector_scratch_probes.hpp)
add_custom_command(OUTPUT ${VECTOR_SCRATCH_PROBES}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/port/vector_scratch_probes.py
        ${CMAKE_SOURCE_DIR} ${VECTOR_SCRATCH_PROBES}
    DEPENDS ${CMAKE_SOURCE_DIR}/scripts/port/vector_scratch_probes.py
        ${CMAKE_SOURCE_DIR}/game/src/object/event/event_func.cpp
        ${CMAKE_SOURCE_DIR}/game/src/script/effscript.cpp
        ${CMAKE_SOURCE_DIR}/game/src/object/world/editexception.cpp
    VERBATIM)
target_sources(darkchronicle_tests PRIVATE ${VECTOR_SCRATCH_PROBES})
