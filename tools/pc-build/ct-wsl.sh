#!/usr/bin/env bash
set -euo pipefail
runtime="$PWD/../../../ct-build-deps/rust/1.99.0-gnullvm/bin/libunwind.dll"
cd "$HOME/ct-pre"
exec > >(tee -a build.log) 2>&1
export PATH="$PWD/llvm/bin:$HOME/.cargo/bin:/usr/bin:/bin"
export CT_DEPS_ROOT="$PWD/ct-build-deps"
export CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER=x86_64-w64-mingw32-clang
jobs=12
configure=0
rust_tests=0
wamr=ON
fresh=()
targets=()
while (($#)); do
    case "$1" in
        --jobs) jobs=${2:?missing job count}; shift 2 ;;
        --configure) configure=1; shift ;;
        --rust-tests) rust_tests=1; shift ;;
        --wamr) wamr=ON; shift ;;
        --no-wamr) wamr=OFF; shift ;;
        --fresh) configure=1; fresh=(--fresh); shift ;;
        --target) targets+=("${2:?missing target}"); shift 2 ;;
        *) echo "Unknown option $1" >&2; exit 2 ;;
    esac
done
[[ $jobs =~ ^([1-9]|[12][0-9]|3[0-2])$ ]] || { echo "Use 1 to 32 jobs"; exit 2; }
export CARGO_BUILD_JOBS="$jobs" CMAKE_BUILD_PARALLEL_LEVEL="$jobs"
export CCACHE_DIR="$PWD/cache/cxx"
export CCACHE_COMPILERTYPE=clang
export SCCACHE_DIR="$PWD/cache/rust"
export SCCACHE_SERVER_PORT=42317
export RUSTC_WRAPPER="$PWD/sccache"
echo "WSL2 Windows-native build with $jobs jobs, ccache and sccache"
export NINJA_STATUS='[%f/%t %es] '
sdk="$PWD/streamline-sdk-v2.14.16"
vk="$CT_DEPS_ROOT/vulkan/Vulkan-Loader-1.4.370-build/loader"
# Retain Cargo fingerprints and per-target ThinLTO entries across CMake rebuilds.
mkdir -p build cache
retain_directory() {
    local dir=$1 store=$2
    if [[ ! -e cache/$store && -d build/$dir && ! -L build/$dir ]]; then
        mv "build/$dir" "cache/$store"
    fi
    mkdir -p "cache/$store"
    if [[ ! -e build/$dir ]]; then
        ln -s "../cache/$store" "build/$dir"
    fi
}
retain_directory lto-cache thinlto
retain_directory cargo cargo-target
# Kazarov tracks the generated archive as an input. Preserve its modification time.
if [[ ! -e build/assets/data.zip && -f cache/gameplay-seed.zip ]]; then
    mkdir -p build/assets
    cp -p cache/gameplay-seed.zip build/assets/data.zip
fi
if [[ ! -f build/build.ninja || $configure == 1 ]] ||
   ! grep -q "^CT_GEORAMOD_WASM:BOOL=$wamr$" build/CMakeCache.txt ||
   ! grep -q '^CMAKE_CXX_COMPILER_LAUNCHER:.*=/usr/bin/ccache$' build/CMakeCache.txt ||
   ! grep -q '^CT_TEST_TIMEOUT:.*=60$' build/CMakeCache.txt; then
    cp "$runtime" ct-build-deps/libunwind.dll
    sed "s|/opt/llvm|$PWD/llvm|g;s|/opt/deps|$CT_DEPS_ROOT|g" src/tools/ci/windows-toolchain.cmake > toolchain.cmake
    cmake "${fresh[@]}" -S src -B build -G Ninja -C src/tools/ci/dependencies.cmake \
        -DCMAKE_TOOLCHAIN_FILE="$PWD/toolchain.cmake" -DPLATFORM=PC -DCMAKE_BUILD_TYPE=Release \
        -DCT_GEORAMOD_WASM:BOOL="$wamr" \
        -DCMAKE_C_COMPILER_LAUNCHER:FILEPATH=/usr/bin/ccache -DCMAKE_CXX_COMPILER_LAUNCHER:FILEPATH=/usr/bin/ccache \
        -DCT_BUILD_TESTS=ON -DCT_TEST_TIMEOUT=60 -DCT_SYMBOLS=embedded -DCT_LUAU_PRECOMPILE=OFF \
        -DKZ_UNWIND_DLL="$CT_DEPS_ROOT/libunwind.dll" \
        -DCT_WINDOWS_EXECUTABLE_NAME=darkchronicle-raster-build -DKZ_PORT_RAY_TRACING=OFF -DKZ_PORT_NRD=OFF \
        -DSDL3_DIR="$CT_DEPS_ROOT/sdl/SDL3-3.4.22/x86_64-w64-mingw32/lib/cmake/SDL3" \
        -DKZ_FFMPEG_DIR="$CT_DEPS_ROOT/ffmpeg" -DKZ_PORT_STREAMLINE_SDK="$sdk" \
        -DKZ_PORT_STREAMLINE_CRT_DIR="$sdk/redist/x64" \
        -DVulkan_INCLUDE_DIR="$CT_DEPS_ROOT/vulkan/Vulkan-Headers-1.4.370/include" \
        -DVulkan_LIBRARY="$vk/vulkan-1.dll" -DKZ_VULKAN_RUNTIME_DIR="$vk" \
        -DGLSLANG_VALIDATOR="$PWD/glsl/bin/glslang" -DINSTALLED_CXXBRIDGE="$HOME/.cargo/bin/cxxbridge"
fi
if (( ! ${#targets[@]} )); then targets=(darkchronicle); fi
time cmake --build build --target "${targets[@]}" -j "$jobs"
if ((rust_tests)); then
    export KAZAROV_FFMPEG_INCLUDE="$CT_DEPS_ROOT/ffmpeg/include"
    export KAZAROV_FFMPEG_LIB="$CT_DEPS_ROOT/ffmpeg/lib"
    export KAZAROV_GAMEPLAY_ARCHIVE="$PWD/build/assets/data.zip"
    export KAZAROV_GAMEPLAY_ROOT="$PWD/src/game/gameplay"
    export KAZAROV_FFMPEG="$CT_DEPS_ROOT/ffmpeg/bin/ffmpeg.exe"
    export CC_x86_64_pc_windows_gnullvm=x86_64-w64-mingw32-clang
    export CXX_x86_64_pc_windows_gnullvm=x86_64-w64-mingw32-clang++
    export AR_x86_64_pc_windows_gnullvm=llvm-ar
    cargo test --locked --no-run --target x86_64-pc-windows-gnullvm \
        --target-dir "$PWD/cache/validation-rust" --manifest-path src/tools/kazarov/Cargo.toml \
        --message-format=json-render-diagnostics >build/validation-rust.json
fi
cp -p build/assets/data.zip cache/gameplay-seed.zip.tmp
mv cache/gameplay-seed.zip.tmp cache/gameplay-seed.zip
echo "Staging changed files on Windows"
