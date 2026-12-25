param([ValidateRange(1, 32)][int]$Jobs = 12,
      [string[]]$Targets = @('darkchronicle'),
      [switch]$Tests, [switch]$RasterOnly, [switch]$WindowsBuild, [switch]$Fresh, [switch]$EnableRayTracing)
$ErrorActionPreference = 'Stop'
if ($RasterOnly -and $EnableRayTracing) { throw 'Conflicting renderer selections' }
$RasterOnly = !$EnableRayTracing
$sourceRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$workRoot = Split-Path -Parent $sourceRoot
if ($Tests) {
    $Targets = @($Targets + 'darkchronicle_tests' | Select-Object -Unique)
}
if ($RasterOnly -and !$WindowsBuild) {
    $options = @('--jobs', $Jobs)
    if ($Fresh) { $options += '--fresh' }
    foreach ($target in $Targets) { $options += @('--target', $target) }
    & python.exe (Join-Path $PSScriptRoot 'build_ct_wsl.py') @options
    exit $LASTEXITCODE
}
$ctDeps = Join-Path $workRoot 'ct-build-deps'
$ctRust = Join-Path $ctDeps 'rust\1.99.0-gnullvm\bin'
$ctLlvm = Join-Path $ctDeps 'llvm\llvm-mingw-20260922-ucrt-x86_64\bin'
$env:PATH = "$ctRust;$ctLlvm;$env:PATH"
$env:CARGO_HOME = Join-Path $ctDeps 'cargo-home'
$env:RUSTC = Join-Path $ctRust 'rustc.exe'
$env:CARGO_BUILD_JOBS = '8'
$env:CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER = Join-Path $ctLlvm 'x86_64-w64-mingw32-clang.exe'
$buildName = if ($RasterOnly) { 'windows-native-local-build' } else { 'ct-native-build' }
$ctBuild = Join-Path $workRoot $buildName
$ctLock = [IO.File]::Open((Join-Path $ctBuild '.kazarov-build.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
try {
    & "$ctDeps/cmake/cmake-4.4.5-windows-x86_64/bin/cmake.exe" --build $ctBuild --target @Targets -j $Jobs
    $ctCode = $LASTEXITCODE
} finally {
    $ctLock.Dispose()
}
exit $ctCode
