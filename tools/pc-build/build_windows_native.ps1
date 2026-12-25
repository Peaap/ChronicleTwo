param([ValidateRange(1, 32)][int]$Jobs = 12, [switch]$Fresh, [switch]$Tests, [switch]$WindowsBuild)
$ErrorActionPreference = 'Stop'
$sourceRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$workRoot = Split-Path -Parent $sourceRoot
if ($WindowsBuild -and ($Fresh -or !(Test-Path -LiteralPath (Join-Path $workRoot 'windows-native-local-build/build.ninja')))) {
    # Run the configure script in a child since it reports the CMake exit code with exit.
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'configure_ct_build.ps1') -RasterOnly -Fresh
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
& (Join-Path $PSScriptRoot 'build_ct_native.ps1') -RasterOnly -Jobs $Jobs -Tests:$Tests -WindowsBuild:$WindowsBuild -Fresh:$Fresh
exit $LASTEXITCODE
