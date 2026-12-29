param(
    [int]$Seed = 1234,
    [string]$Build = "$PSScriptRoot/../../../windows-native-build",
    [string]$Data = "$env:LOCALAPPDATA/chronicletwo/data"
)
$ErrorActionPreference = 'Stop'
$old = @{}
Get-ChildItem Env:DC2_* | ForEach-Object { $old[$_.Name] = $_.Value }
Push-Location -LiteralPath $Build
$lock = $null
try {
    $lock = [IO.File]::Open((Join-Path $PWD '.kazarov-build.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    Get-ChildItem Env:DC2_* | Remove-Item
    $env:DC2_NATIVE_60='1';$env:DC2_TIMING_REPLAY='party-loop'
    $env:DC2_GAMEPLAY_STATS='1'
    $d=Join-Path $PWD ('launcher-check/party-loop-'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path "$d/saves" -Force | Out-Null
    @{preset='Enhanced'} |
        ConvertTo-Json | Set-Content "$d/balance.json" -Encoding ascii
    Set-Content "$d/config.json" '{"game":{"dialogue_auto_advance":true,"autosave":false,"skip_intro":true},"video":{"interpolation":false,"vsync":false}}' -Encoding ascii
    Set-Content "$d/schedule.input" "30 cross`n40`n290 cross`n300`n360 cross`n370`n430 cross`n440`n520 cross`n530`n" -Encoding ascii
    for ($tick = 590; $tick -le 1850; $tick += 70) {
        Add-Content "$d/schedule.input" "$tick cross`n$($tick + 10)" -Encoding ascii
    }
    $d
    foreach ($mode in 'clear','reload') {
        $env:DC2_PARTY_TEST = $mode
        $target = 'dungeon:1:4'
        if ($mode -eq 'reload') {
            $target = 'title'
            $slots = @(Get-ChildItem "$d/saves/saves/*.json")
            if ($slots.Count -ne 1) { throw "Expected one new save" }
            $env:DC2_LAUNCH_SAVE = $slots[0].Name
        }
        $log = "$d/$mode.log"
        & ./darkchronicle-raster-build.exe --offscreen --window 640x360 --jump $target --fast-load `
            --run-dir "$d" --save "$d/saves" --data "$Data" --input "$d/schedule.input" `
            --seed $Seed --frames 1950 --screenshot "$d/$mode.png" --input-fields --skip-events --invincible 2>&1 | Out-File $log -Encoding utf8
        $rc = $LASTEXITCODE
        $lines = Get-Content $log
        $lines | Where-Object { $_ -match 'launcher:|party-loop' }
        if ($rc -or $lines -match 'party-loop FAIL' -or
            $lines -notcontains "party-loop PASS $mode training=1 resident_bonus=0 active=4") { throw "Replay failed in $mode" }
    }
    $events = @(Get-ChildItem -LiteralPath $d -Recurse -Filter '*.csv' |
        ForEach-Object { Import-Csv -LiteralPath $_.FullName } |
        Where-Object { $_.event -in 'floor_enter','floor_clear','floor_exit' })
    if (($events.event -join ',') -ne 'floor_enter,floor_clear,floor_exit') {
        throw "Expected one floor clear and one credit for Cedric across both sessions"
    }
    'PASS exactly one clear and one training credit across both sessions'
} finally {
    if ($lock) { $lock.Dispose() }
    Pop-Location
    Get-ChildItem Env:DC2_* | Remove-Item
    foreach ($name in $old.Keys) { Set-Item "Env:$name" $old[$name] }
}
