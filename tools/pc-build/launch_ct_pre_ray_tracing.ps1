param([string]$Window, [switch]$ShowFps, [switch]$WindowsBuild)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'launch_ct_native.ps1') -RasterOnly -Window $Window -ShowFps:$ShowFps -WindowsBuild:$WindowsBuild
