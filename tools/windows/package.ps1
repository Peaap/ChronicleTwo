# Packages CMake's program/runtime list and the gameplay archive seed.
param([Parameter(Mandatory)][string]$BuildDirectory,
      [Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/common.ps1"
$build = Resolve-CheckoutPath $BuildDirectory
$archive = Resolve-CheckoutPath $Destination
& "$PSScriptRoot/check-runtime.ps1" -BuildDirectory $build
$manifest = Join-Path $build 'windows-runtime-files.txt'
$names = @(Get-Content -LiteralPath $manifest | Where-Object { $_.Trim() })
if ('darkchronicle.exe' -notin $names -or 'dc2data.exe' -notin $names -or 'vulkan-1.dll' -notin $names) {
    throw 'The runtime manifest is incomplete. Reconfigure and build first.'
}
$paths = foreach ($name in $names) {
    if ($name -ne [IO.Path]::GetFileName($name) -or $name -notmatch '\.(exe|dll|txt)$') {
        throw "Unexpected runtime manifest entry: $name"
    }
    $path = Join-Path $build $name
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing runtime file: $path" }
    $path
}
$gameplay = Join-Path $build 'assets/data.zip'
if (!(Test-Path -LiteralPath $gameplay -PathType Leaf)) { throw "Missing gameplay archive: $gameplay" }
$packageFiles = @($paths) + @($gameplay)
$scripts = Join-Path $build 'scripts'
foreach ($name in 'max','monica') {
    if (!(Test-Path -LiteralPath (Join-Path $scripts "mainchr/$name.seq") -PathType Leaf)) { throw "Missing sequence for $name" }
}
$packageFiles += $scripts
# The message font ships beside the executable with Kosugi's licence and the notice of what was changed.
$yogaLicense = Join-Path $build 'Yoga-LICENSE.txt'
if (Test-Path -LiteralPath $yogaLicense) { $packageFiles += $yogaLicense }
$fonts = Join-Path $build 'fonts'
if (!(Test-Path -LiteralPath (Join-Path $fonts 'ChronicleTwoMessage-Regular.ttf') -PathType Leaf)) { throw "Missing message font: $fonts" }
$packageFiles += $fonts
foreach ($folder in 'glyphs','ui','notifications') {
    $path = Join-Path $build $folder
    if (!(Test-Path -LiteralPath $path -PathType Container)) { throw "Missing runtime folder $path" }
    $packageFiles += $path
}

$cmakeCache = Join-Path $build 'CMakeCache.txt'
$tracyEnabled = @(Get-Content -LiteralPath $cmakeCache | Where-Object { $_ -eq 'CT_ENABLE_TRACY:BOOL=ON' }).Count -ne 0
if ($tracyEnabled) {
    $tracyLicense = Join-Path $build 'Tracy-LICENSE.txt'
    if (!(Test-Path -LiteralPath $tracyLicense -PathType Leaf)) { throw "Missing Tracy license: $tracyLicense" }
    $packageFiles += $tracyLicense
}
# Copy only compiled sequences, even with older sources in an incremental build.
$temp = Join-Path ([IO.Path]::GetTempPath()) ("ct-seq-" + [guid]::NewGuid().ToString("N"))
try {
    $dest = Join-Path $temp 'scripts'
    foreach ($file in Get-ChildItem -LiteralPath $scripts -Recurse -File -Filter '*.seq') {
        $name = $file.FullName.Substring((Get-Item -LiteralPath $scripts).FullName.Length + 1)
        $target = Join-Path $dest $name
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        Copy-Item -LiteralPath $file.FullName -Destination $target
    }
    $packageFiles = @($packageFiles | Where-Object { $_ -ne $scripts }) + @($dest)
    Compress-Archive -LiteralPath $packageFiles -DestinationPath $archive -Force
} finally {
    if ((Test-Path -LiteralPath $temp) -and (Resolve-Path -LiteralPath $temp).Path -eq [IO.Path]::GetFullPath($temp) -and
        [IO.Path]::GetFileName($temp) -match '^ct-seq-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $temp -Recurse -Force
    }
}
Write-Output "Packaged $($paths.Count) program/runtime files, data.zip, scripts/, fonts/ and Windows UI assets in $archive."
