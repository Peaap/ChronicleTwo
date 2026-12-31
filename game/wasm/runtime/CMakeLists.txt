enable_language(C)
set(WAMR_ROOT_DIR "${ct_wamr_SOURCE_DIR}")
set(WAMR_BUILD_PLATFORM windows)
set(WAMR_BUILD_TARGET X86_64)
if(MINGW)
    set(CMAKE_ASM_COMPILER "${CMAKE_C_COMPILER}")
    enable_language(ASM)
endif()
set(WAMR_BUILD_INTERP 1)
set(WAMR_BUILD_INSTRUCTION_METERING 1)
# LLVM-MinGW uses the interpreter's software checks in place of MSVC SEH.
set(WAMR_DISABLE_HW_BOUND_CHECK 1)
foreach(feature IN ITEMS FAST_INTERP AOT JIT FAST_JIT LIBC_BUILTIN LIBC_WASI SIMD MULTI_MODULE
                         THREAD_MGR SHARED_MEMORY BULK_MEMORY REF_TYPES SHRUNK_MEMORY
                         EXTENDED_CONST_EXPR MEMORY64 GC CUSTOM_NAME_SECTION)
    set(WAMR_BUILD_${feature} 0)
endforeach()
include("${WAMR_ROOT_DIR}/build-scripts/runtime_lib.cmake")
# 2.4.6 meters a local countdown but has no API to return unused fuel.
# Mirror the countdown in the execution environment so a host tick can span
# multiple calls. Never modify the shared dependency tree. Review on upgrades.
set(classic "${WAMR_ROOT_DIR}/core/iwasm/interpreter/wasm_interp_classic.c")
file(READ "${classic}" original)
string(SHA256 reviewed "${original}")
if(NOT reviewed STREQUAL "0fbb845ce4f8cc5633493d96a00e2ecd5222906b492c1ed29a50795169a5c3b4")
    message(FATAL_ERROR "Review WAMR instruction accounting for this interpreter version")
endif()
string(REPLACE "instructions_left--;" "exec_env->instructions_to_execute = --instructions_left;" metered "${original}")
set(local "${CMAKE_CURRENT_BINARY_DIR}/ct_metered.c")
file(CONFIGURE OUTPUT "${local}" CONTENT
"/* ChronicleTwo modification: expose remaining instruction budget. */
@metered@
int ct_remaining_fuel(WASMExecEnv *env) { return env->instructions_to_execute; }
" @ONLY)
list(FILTER WAMR_RUNTIME_LIB_SOURCE EXCLUDE REGEX "/wasm_interp_classic[.]c$")
list(APPEND WAMR_RUNTIME_LIB_SOURCE "${local}")
add_library(ct_wamr_runtime STATIC ${WAMR_RUNTIME_LIB_SOURCE})
target_include_directories(ct_wamr_runtime SYSTEM PUBLIC "${WAMR_ROOT_DIR}/core/iwasm/include")
target_link_libraries(ct_wamr_runtime PRIVATE ws2_32)
