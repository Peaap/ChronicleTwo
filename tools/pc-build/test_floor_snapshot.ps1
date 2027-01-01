param(
    [switch]$Restart,
    [ValidateSet('Original','Enhanced','Hardcore','Custom')][string]$Preset='Enhanced',
    [switch]$NoStats,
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
    $env:DC2_TRACE_BALANCE='1'
    $env:DC2_NATIVE_60='1';$env:DC2_TIMING_REPLAY='floor-roundtrip'
    if (!$NoStats) { $env:DC2_GAMEPLAY_STATS='1' }
    $d=Join-Path $PWD ('launcher-check/roundtrip-'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path "$d/saves" -Force | Out-Null
    @{preset=$Preset;custom=@{abs_growth_percent=10;fp_percent=125;abs_overflow=$false}} |
        ConvertTo-Json | Set-Content "$d/balance.json" -Encoding ascii
    Set-Content "$d/config.json" '{"game":{"autosave":false,"skip_intro":true},"video":{"interpolation":false,"vsync":false}}' -Encoding ascii
    Set-Content "$d/schedule.input" "30 cross`n40`n290 cross`n300`n360 cross`n370`n430 cross`n440`n520 cross`n530`n" -Encoding ascii
    foreach ($tick in 590,660,730,800,870,940,1010) {
        Add-Content "$d/schedule.input" "$tick cross`n$($tick + 10)" -Encoding ascii
    }
    $d
    if ($Restart) {
        $target = 'dungeon:1:4'
        $expected = 'floor-snapshot rewards money=137 repairs=5 pies=1 abs=3.00'
        foreach ($mode in 'save','return','verify') {
            $env:DC2_FLOOR_TEST = $mode
            $log = "$d/$mode.log"
            if ($mode -ne 'save') {
                $target = 'title'
                $env:DC2_LAUNCH_SAVE = (Get-ChildItem "$d/saves/saves/*.json" |
                    Sort-Object LastWriteTime -Descending | Select-Object -First 1).Name
            }
            & ./darkchronicle-raster-build.exe --offscreen --window 640x360 --jump $target --fast-load `
                --run-dir "$d" --save "$d/saves" --data "$Data" --input "$d/schedule.input" `
                --seed $Seed --frames 1150 --input-fields --skip-events --invincible 2>&1 | Out-File $log -Encoding utf8
            $rc = $LASTEXITCODE
            $lines = Get-Content $log
            if (!($lines -match "^balance: $Preset ")) { throw "Wrong preset in $mode" }
            $lines | Where-Object { $_ -match 'launcher:|floor-snapshot' }
            if ($rc -or $lines -match 'floor-snapshot (FAIL|mismatch)' -or
                $lines -notcontains "floor-snapshot PASS $mode") { throw "Replay failed in $mode" }
            $count = if ($mode -eq 'return') { 2 } else { 1 }
            if (@($lines -eq $expected).Count -ne $count) { throw "Incorrect rewards in $mode" }
            if ($mode -ne 'save' -and (@($lines -match 'launcher: loaded').Count -ne 1 -or
                @($lines -match 'resumed stage=1 floor=[34] matched=1 campaign=1 rng=1').Count -ne $count)) {
                throw "Missing restore in $mode"
            }
        }
        $slots = @(Get-ChildItem "$d/saves/saves/*.json" | Sort-Object LastWriteTime)
        if ($slots.Count -ne 2) { throw 'Expected two independent save slots' }
        $away, $returned = $slots | ForEach-Object { Get-Content -LiteralPath $_.FullName -Raw | ConvertFrom-Json -AsHashtable }
        if (!$away.pc.progression.data.dungeonSnapshot.parent -or $returned.pc.progression.data.dungeonSnapshot.parent -or
            !$away.save.user_data -or (ConvertTo-Json $away.save.user_data -Compress -Depth 80) -cne
            (ConvertTo-Json $returned.save.user_data -Compress -Depth 80)) { throw 'Parent lifetime or player data mismatch' }
        "PASS seed=$Seed three launches, full player records equal"
        return
    }
    & ./darkchronicle-raster-build.exe --offscreen --window 640x360 --jump dungeon:1:4 --fast-load --run-dir "$d" --save "$d/saves" --data "$Data" --input "$d/schedule.input" --seed $Seed --frames 1300 --input-fields --skip-events --invincible --screenshot "$d/after.png" 2>&1 | Out-File "$d/load.log" -Encoding utf8
    $rc=$LASTEXITCODE
    Select-String -Path "$d/load.log" -Pattern 'floor-snapshot|assert|fatal|crash' | ForEach-Object {$_.Line}
    Get-Content "$d/load.log" -Tail 3
    if ($rc) { throw "Game exited with $rc" }
    foreach ($line in @('refused ready=1 layout=0','restored matched=1 campaign=1 rng=1','PASS resumed=120')) {
        if (!(Select-String -Path "$d/load.log" -SimpleMatch "floor-snapshot $line" -Quiet)) {
            throw "Missing check $line"
        }
    }
    if (Select-String -Path "$d/load.log" -Pattern 'floor-snapshot (FAIL|mismatch)' -Quiet) {
        throw 'Snapshot replay failed'
    }
    $route = 'stats disabled'
    if (!$NoStats) {
        $events = Import-Csv -Path "$d/saves/gameplay-stats/*.csv"
        $route = ($events | Where-Object event -eq floor_enter | ForEach-Object { "$($_.stage)/$($_.floor)" }) -join ','
        if ($route -ne '1/4,1/3,1/4') { throw "Unexpected route $route" }
    }
    foreach ($name in 'before','away','returned') {
        if ((Get-Item "$d/saves/$name.png").Length -eq 0) { throw "Empty image $name" }
    }
    "PASS seed=$Seed route=$route"
} finally {
    if ($lock) { $lock.Dispose() }
    Get-ChildItem Env:DC2_* | Remove-Item
    foreach ($name in $old.Keys) { Set-Item "Env:$name" $old[$name] }
    Pop-Location
}
