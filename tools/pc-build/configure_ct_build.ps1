param([switch]$Fresh, [switch]$RasterOnly, [switch]$EnableRayTracing)
$ErrorActionPreference = 'Stop'
if ($RasterOnly -and $EnableRayTracing) { throw 'Conflicting renderer selections' }
$RasterOnly = !$EnableRayTracing
$sourceRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$workRoot = Split-Path -Parent $sourceRoot
$ctSource = $sourceRoot.Replace('\','/')
$ctDeps = (Join-Path $workRoot 'ct-build-deps').Replace('\','/')
$buildName = if ($RasterOnly) { 'windows-native-local-build' } else { 'ct-native-build' }
$exeName = if ($RasterOnly) { 'darkchronicle-raster-build' } else { 'darkchronicle-native60-build' }
$rayTracing = if ($RasterOnly) { 'OFF' } else { 'ON' }
$ctBuild = (Join-Path $workRoot $buildName).Replace('\','/')
$ctStreamline = (Join-Path $workRoot 'streamline-sdk-v2.14.16').Replace('\','/')
$ctRust = "$ctDeps/rust/1.99.0-gnullvm/bin"
$ctLlvm = "$ctDeps/llvm/llvm-mingw-20260922-ucrt-x86_64/bin"
$ctCmake = Join-Path $ctDeps 'cmake\cmake-4.4.5-windows-x86_64\bin\cmake.exe'
$env:PATH = "$ctRust;$ctLlvm;$env:PATH"
$env:CARGO_HOME = Join-Path $ctDeps 'cargo-home'
$env:CT_DEPS_ROOT = $ctDeps
$env:RUSTC = Join-Path $ctRust 'rustc.exe'
$env:CARGO_BUILD_JOBS = '8'
$env:CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER = Join-Path $ctLlvm 'x86_64-w64-mingw32-clang.exe'
$ctPython = (Get-Command python.exe).Source.Replace('\','/')
# Build the array outside the if: a one-item array returned from an if becomes a plain
# string, and splatting a string passes each character as its own argument.
$ctFreshArgs = @(if ($Fresh) { '--fresh' })
$ctNrd = "$ctDeps/nrd-4.18.0"
& $ctCmake @ctFreshArgs -S $ctSource -B $ctBuild -G Ninja -C "$ctSource/tools/ci/dependencies.cmake" `
    -DPLATFORM=PC -DCMAKE_BUILD_TYPE=Release -DCT_BUILD_TESTS=ON -DCT_SYMBOLS=embedded `
    "-DCT_WINDOWS_EXECUTABLE_NAME=$exeName" "-DKZ_PORT_RAY_TRACING=$rayTracing" `
    "-DCMAKE_CXX_COMPILER=$ctLlvm/clang++.exe" "-DCMAKE_C_COMPILER=$ctLlvm/clang.exe" `
    "-DCMAKE_RC_COMPILER=$ctLlvm/windres.exe" "-DCMAKE_MAKE_PROGRAM=$ctDeps/ninja/ninja.exe" `
    "-DPython3_EXECUTABLE=$ctPython" `
    "-DSDL3_DIR=$ctDeps/sdl/SDL3-3.4.22/x86_64-w64-mingw32/lib/cmake/SDL3" `
    "-DKZ_FFMPEG_DIR=$ctDeps/ffmpeg" `
    "-DKZ_PORT_STREAMLINE_SDK:PATH=$ctStreamline" `
    "-DKZ_PORT_STREAMLINE_CRT_DIR:PATH=$ctStreamline/redist/x64" `
    "-DKZ_PORT_NRD=$rayTracing" "-DKZ_PORT_NRD_ROOT=$ctNrd" "-DKZ_PORT_NRD_LIBRARY=$ctNrd/libNRD.a" `
    "-DKZ_PORT_NRD_SHADERMAKE_LIBRARY=$ctNrd/libShaderMakeBlob.a" `
    "-DVulkan_INCLUDE_DIR=$ctDeps/vulkan/Vulkan-Headers-1.4.370/include" `
    "-DVulkan_LIBRARY=$ctDeps/vulkan/Vulkan-Loader-1.4.370-build/loader/vulkan-1.dll" `
    "-DKZ_VULKAN_RUNTIME_DIR=$ctDeps/vulkan/Vulkan-Loader-1.4.370-build/loader" `
    "-DGLSLANG_VALIDATOR=$ctDeps/glslang-16.7.0/bin/glslang.exe" `
    "-DRust_COMPILER=$ctRust/rustc.exe" "-DRust_CARGO=$ctRust/cargo.exe" `
    '-DRust_CARGO_TARGET=x86_64-pc-windows-gnullvm' "-DINSTALLED_CXXBRIDGE=$ctRust/cxxbridge.exe" `
    "-DCT_WINDOWS_CARGO_HOME=$($env:CARGO_HOME.Replace('\','/'))"
exit $LASTEXITCODE
