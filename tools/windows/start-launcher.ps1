param([switch]$BuildOnly,[switch]$Check,[string]$OutputRoot)
$ErrorActionPreference='Stop'
$repo=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
if (!$OutputRoot) { $OutputRoot=Split-Path -Parent $repo }
$src=Join-Path $PSScriptRoot 'Updater'
$build=Join-Path $OutputRoot 'windows-native-build'
$artifacts=Join-Path $build 'native-helper'
$published=Join-Path $artifacts 'published'
$exe=Join-Path $OutputRoot 'DarkChronicle.Launcher.exe'
$version=(Get-Content -LiteralPath "$src/releases.json" -Raw | ConvertFrom-Json)[0].version
$inputs=Get-ChildItem -LiteralPath $src -File
if (!(Test-Path -LiteralPath $exe) -or ($inputs | Where-Object { $_.LastWriteTimeUtc -gt (Get-Item -LiteralPath $exe).LastWriteTimeUtc })) {
    & dotnet publish "$src/Updater.csproj" -c Release "-p:Version=$version" -p:IncludeSourceRevisionInInformationalVersion=false -p:DebugType=None --nologo --artifacts-path "$artifacts/obj" -o $published
    if ($LASTEXITCODE) { throw 'Native Home bootstrap build failed. Check the .NET 10 SDK.' }
    Copy-Item -LiteralPath "$published/DarkChronicle.Launcher.exe" -Destination $exe -Force
}
if ($Check) {
    & python.exe -B "$repo/tools/pc-build/test_r6_home.py" --build $build --data "$env:LOCALAPPDATA/chronicletwo/data"
    exit $LASTEXITCODE
}
if (!$BuildOnly) {
    Start-Process -FilePath $exe -WorkingDirectory $OutputRoot -WindowStyle Hidden
}
