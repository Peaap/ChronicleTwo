param([string]$Window, [switch]$ShowFps, [switch]$FirstDungeon, [switch]$RasterOnly, [switch]$WindowsBuild, [switch]$EnableRayTracing)
$ErrorActionPreference = 'Stop'
if ($RasterOnly -and $EnableRayTracing) { throw 'Conflicting renderer selections' }
$RasterOnly = !$EnableRayTracing
$sourceRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$workRoot = Split-Path -Parent $sourceRoot
if ($RasterOnly -and $FirstDungeon) { throw 'Choose either the raster build or the first dungeon trial.' }
$buildName = if (!$RasterOnly) { 'ct-native-build' } elseif ($WindowsBuild) { 'windows-native-local-build' } else { 'windows-native-build' }
$compiledName = if ($RasterOnly) { 'darkchronicle-raster-build.exe' } else { 'darkchronicle-native60-build.exe' }
$build = Join-Path $workRoot $buildName
$compiled = Join-Path $build $compiledName
$playtestName = if ($RasterOnly) { 'darkchronicle-raster' } elseif ($FirstDungeon) { 'darkchronicle' } else { 'darkchronicle-native60' }
$playtest = Join-Path $build "$playtestName.exe"
$profileName = if ($RasterOnly) { 'windows-native-profile' } elseif ($FirstDungeon) { 'first-floor-trial/profile' } else { 'native60-profile' }
$profile = Join-Path $workRoot $profileName
$data = Join-Path $env:LOCALAPPDATA 'chronicletwo\data'

try {
    $buildLock = [IO.File]::Open((Join-Path $build '.kazarov-build.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
} catch [IO.IOException] {
    throw 'Wait for the ChronicleTwo build to finish before starting the playtest.'
}
try {
    if ((Get-Process -Name $playtestName -ErrorAction SilentlyContinue).Path -contains $playtest) {
        throw 'Close the running ChronicleTwo playtest before starting the updated build.'
    }
    [IO.File]::Copy($compiled, $playtest, $true)
    $env:DC2_NATIVE_60 = '1'
    $env:DC2_FIRST_FLOOR_60 = '0'
    if ($RasterOnly) { $env:DC2_NATIVE_HOME = '1' }
    $playtestArgs = @(
        '--run-dir', ('"{0}"' -f $profile), '--data', ('"{0}"' -f $data)
    )
    if ($FirstDungeon) { $playtestArgs += @('--save', ('"{0}"' -f (Join-Path $env:LOCALAPPDATA 'chronicletwo\saves')), '--jump', 'dungeon:0:1', '--fast-load', '--skip-events', '--seed', '1234') }
    if ($Window) { $playtestArgs += @('--window', $Window) }
    if ($ShowFps) { $playtestArgs += '--show-fps' }
    Start-Process -FilePath $playtest -WorkingDirectory $build -ArgumentList $playtestArgs -WindowStyle Normal
} finally {
    $buildLock.Dispose()
}
