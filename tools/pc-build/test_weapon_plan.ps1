param(
    [string]$Build = "$PSScriptRoot/../../../windows-native-build",
    [string]$Data = "$env:LOCALAPPDATA/chronicletwo/data"
)
$ErrorActionPreference = 'Stop'
$oldNative = $env:DC2_NATIVE_60
$inputs=Get-Content "$PSScriptRoot/../input/weapon-build-up-plan.input"|Where-Object {$_ -match '^\d+' -and [int]($_.Split(' ')[0]) -lt 1200}
Push-Location -LiteralPath $Build
try {
    $env:DC2_NATIVE_60='1'
    $d=Join-Path $PWD ('launcher-check/v02-plan-'+[guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory "$d/saves" -Force|Out-Null
    $d
    Set-Content "$d/config.json" '{"game":{"autosave":false},"video":{"interpolation":false,"vsync":false}}' -Encoding ascii
    function Invoke-PlanReplay($name,$inputRows,$later,$end) {
    Set-Content "$d/plan.input" $inputRows -Encoding ascii
    if ($later){Add-Content "$d/plan.input" $later -Encoding ascii}
    & ./darkchronicle-raster-build.exe --offscreen --window 1280x720 --jump town:10 --fast-load --run-dir "$d" --save "$d/saves" --data $Data --input "$d/plan.input" --frames $end --screenshot "$d/$name.png" *> "$d/$name.log"
    if ($LASTEXITCODE){Get-Content "$d/$name.log" -Tail 8;throw 'replay failed'}
    Get-Content "$d/$name.log" -Tail 1
    }
    Invoke-PlanReplay compare $inputs "1170 cross`n1176`n1200 right`n1206`n1230 cross`n1236" 1270
    $pin = Join-Path $d 'saves/weapon-plan-1.txt'
    if ((Get-Content -LiteralPath $pin -Raw).Trim() -ne '1 90 2 3 4') { throw 'Wrong detour' }
    $base=$inputs|Where-Object {[int]($_.Split(' ')[0]) -lt 1050}
    Invoke-PlanReplay plan $base "1070 cross`n1076`n1100 triangle`n1106" 1150
    Invoke-PlanReplay restore $base "" 1060
    Invoke-PlanReplay replace $base "1070 cross`n1076`n1100 left`n1106`n1130 cross`n1136" 1180
    if ((Get-Content -LiteralPath $pin -Raw).Trim() -ne '1 2 3 4') { throw 'Replacement failed' }
    Invoke-PlanReplay unpin $base "1070 cross`n1076`n1100 cross`n1106" 1150
    if (Test-Path -LiteralPath $pin) { throw 'Pin still present' }
    Write-Output 'Weapon route replay passed'
} finally {
    $env:DC2_NATIVE_60 = $oldNative
    Pop-Location
}
