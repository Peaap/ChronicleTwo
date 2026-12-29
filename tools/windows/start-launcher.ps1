param([switch]$BuildOnly, [switch]$Check)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$base = Split-Path -Parent $repo
$src = Join-Path $PSScriptRoot 'Launcher'
$build = Join-Path $base 'windows-native-build'
$out = Join-Path $build 'Launcher'
$exe = Join-Path $base 'DarkChronicle.Launcher.exe'
$assets = Join-Path $base 'Development\dark-chronicle-launcher\assets'
$inputs = @(Get-ChildItem -LiteralPath $src -Recurse -File | Where-Object { $_.FullName -notmatch '\\(obj|bin)\\' })
$icon = Join-Path $assets 'launcher.ico'
$inputs += Get-Item -LiteralPath (Join-Path $repo 'game/src/platform/balance-presets.json')
$iconArgs = @()
if (Test-Path -LiteralPath $icon -PathType Leaf) {
    $inputs += Get-Item -LiteralPath $icon
    $iconArgs += "-p:ApplicationIcon=$icon"
}
if (!(Test-Path -LiteralPath $exe) -or ($inputs | Where-Object { $_.LastWriteTimeUtc -gt (Get-Item -LiteralPath $exe).LastWriteTimeUtc })) {
    $published = Join-Path $build 'launcher-artifacts\published'
    $releases = Get-Content -LiteralPath (Join-Path $src 'releases.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $version = @($releases)[0].version
    if ($version -notmatch '^\d+\.\d+\.\d+(-[a-zA-Z0-9.-]+)?$') { throw 'Invalid launcher release version' }
    & dotnet publish (Join-Path $src 'DarkChronicle.Launcher.csproj') -c Release -r win-x64 --self-contained false -p:PublishSingleFile=true "-p:Version=$version" -p:IncludeSourceRevisionInInformationalVersion=false @iconArgs --nologo --artifacts-path (Join-Path $build 'launcher-artifacts') -o $published
    if ($LASTEXITCODE) { throw 'Launcher build failed. Install the .NET 10 SDK for Windows.' }
    Copy-Item -LiteralPath (Join-Path $published 'DarkChronicle.Launcher.exe') -Destination $exe -Force
}
foreach ($name in 'key-art.jpg','logo.png') {
    $art = Join-Path $assets $name
    if (Test-Path -LiteralPath $art) {
        $null = New-Item -ItemType Directory -Path (Join-Path $out 'assets') -Force
        $target = Join-Path $out "assets/$name"
        if (!(Test-Path -LiteralPath $target) -or (Get-FileHash -LiteralPath $art).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
            Copy-Item -LiteralPath $art -Destination $target -Force
        }
    }
}
if ($Check) {
    $dir = Join-Path $build 'launcher-check\ui'
    $slots = Join-Path $dir 'saves\saves'
    $null = New-Item -ItemType Directory -Path $slots -Force
    Copy-Item -Path (Join-Path $base 'windows-native-profile\saves\saves\*.json') -Destination $slots
    Copy-Item -LiteralPath (Join-Path $base 'windows-native-profile\config.json') -Destination $dir
    $run = Start-Process -FilePath $exe -WindowStyle Hidden -ArgumentList @(('"{0}"' -f $repo),'--check',('"{0}"' -f $dir)) -PassThru -Wait
    Get-Content -LiteralPath (Join-Path $dir 'check.log')
    exit $run.ExitCode
}
if (!$BuildOnly) {
    Start-Process -FilePath $exe -ArgumentList ('"{0}"' -f $repo) -WindowStyle Normal
}
