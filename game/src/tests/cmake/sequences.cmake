# Script decoder, command catalog and corpus survey for the native sequence runtime.
add_test(NAME Sequences.Tools
    COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s "${CMAKE_SOURCE_DIR}/tools/luau" -p "test_*.py")
set_tests_properties(Sequences.Tools PROPERTIES LABELS cpu TIMEOUT 300
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# The checked-in catalog and report must match the published corpus; skipped without game data.
add_test(NAME Sequences.Survey
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/luau/survey.py" --check --dc2data $<TARGET_FILE:dc2data>)
set_tests_properties(Sequences.Survey PROPERTIES LABELS cpu SKIP_RETURN_CODE 77 TIMEOUT 600)

# The runtime tests assemble a scripts directory from their modules and the shared vm library.
target_compile_definitions(darkchronicle_tests PRIVATE
    CT_TEST_LUAU_DIR="${CMAKE_SOURCE_DIR}/game/src/tests/sequences"
    CT_LUAU_SOURCE_DIR="${CMAKE_SOURCE_DIR}/game/src/sequences")

# Check every native binding, module and import against the actual shipped scripts.
add_test(NAME Sequences.Audit
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/sequences/audit.py"
        "${CMAKE_BINARY_DIR}/scripts" "${CMAKE_BINARY_DIR}/sequence-audit.json")
set_tests_properties(Sequences.Audit PROPERTIES LABELS cpu TIMEOUT 120)
