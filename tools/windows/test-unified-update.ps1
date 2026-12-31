#requires -Version 7.3
# Run with an extracted, signed WPF installation and a signed local component feed.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OldInstallation,
    [Parameter(Mandatory)][string]$ReleaseDirectory,
    [Parameter(Mandatory)][string]$ProfileCopy,
    [Parameter(Mandatory)][string]$Data
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$old=(Resolve-Path -LiteralPath $OldInstallation).Path
$feed=(Resolve-Path -LiteralPath $ReleaseDirectory).Path
$profile=(Resolve-Path -LiteralPath $ProfileCopy).Path
$archive=(Resolve-Path -LiteralPath $Data).Path
$fixture=Join-Path ([IO.Path]::GetTempPath()) ("ct-r8-"+[guid]::NewGuid().ToString("N"))
$client=Join-Path $fixture 'migrated'
$appDataRoot=Join-Path $fixture 'chronicletwo'
Write-Host "Disposable test retained at $fixture"
New-Item -ItemType Directory -Path "$appDataRoot/datapacks/Local Mod","$appDataRoot/mods/example" -Force | Out-Null
Copy-Item -LiteralPath $old -Destination $client -Recurse
Copy-Item -LiteralPath $profile -Destination "$appDataRoot/playtest" -Recurse
New-Item -ItemType File -Path "$appDataRoot/playtest/saves/home.fixture" -Force | Out-Null
'{"schema_version":1,"load_order":["Local Mod"]}' | Set-Content "$appDataRoot/datapacks/datapacks.json"
'Local mod fixture' | Set-Content "$appDataRoot/datapacks/Local Mod/untouched.txt"
New-Item -ItemType Directory -Path "$appDataRoot/GeoraMod/Local Mod" -Force | Out-Null
'{"schema_version":1,"load_order":["Local Mod"]}' | Set-Content "$appDataRoot/GeoraMod/mods.json"
'Imported copy' | Set-Content "$appDataRoot/GeoraMod/Local Mod/untouched.txt"
'{"schema_version":1,"load_order":["example"]}' | Set-Content "$appDataRoot/mods/mods.json"
'custom' | Set-Content "$appDataRoot/mods/example/user.txt"
New-Item -ItemType Directory -Path "$client/Game/mods/extra" -Force | Out-Null
'loose original file' | Set-Content "$client/Game/mods/extra/foo.json"
Get-ChildItem $appDataRoot -File -Recurse | Where-Object FullName -NotLike "*\playtest\logs\*" | Get-FileHash | Select-Object Path,Hash |
    ConvertTo-Json | Set-Content "$fixture/before.json"
$vars=@{}
try {
    foreach ($key in @(Get-ChildItem Env: | Where-Object Name -Match '^(DC2_|KZ_|LOCALAPPDATA$|APPDATA$)')) {
        $vars[$key.Name]=$key.Value
        [Environment]::SetEnvironmentVariable($key.Name,$null)
    }
    $env:LOCALAPPDATA=$fixture
    $env:APPDATA=$fixture
    $env:DC2_UPDATE_SOURCE=$feed
    foreach ($step in 'bridge','verify','handoff') {
        dotnet run --project "$PSScriptRoot/UpdaterTests/UpdaterTests.csproj" -c Release --artifacts-path "$fixture/out" -- $step $client $archive
        if ($LASTEXITCODE) { throw "Failed $step" }
    }
} finally {
    [Environment]::SetEnvironmentVariable('DC2_UPDATE_SOURCE',$null)
    foreach ($key in $vars.Keys) { [Environment]::SetEnvironmentVariable($key,$vars[$key]) }
}
