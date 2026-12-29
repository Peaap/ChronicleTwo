param(
    [int]$Seed = 1234,
    [ValidateRange(0,6)][int]$Stage = 1,
    [ValidateRange(1,99)][int]$Floor = 4,
    [switch]$RoundTripOnly,
    [switch]$CheckGate,
    [switch]$InteractionOnly,
    [switch]$FullBag,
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
    $env:DC2_NATIVE_60='1';$env:DC2_TIMING_REPLAY='back-floor'
    $env:DC2_GAMEPLAY_STATS='1'
    $d=Join-Path $PWD ('launcher-check/back-floor-'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path "$d/saves" -Force | Out-Null
    @{preset='Enhanced'} |
        ConvertTo-Json | Set-Content "$d/balance.json" -Encoding ascii
    Set-Content "$d/config.json" '{"game":{"dialogue_auto_advance":true,"auto_use_event_item":true,"autosave":true,"skip_intro":true},"video":{"interpolation":false,"vsync":false}}' -Encoding ascii
    $d
    $env:DC2_BACK_ARRIVAL='1'
    $modes = @('save','verify')
    if ($CheckGate) { $modes = @('gate') + $modes }
    if (!$RoundTripOnly) { $modes += @('away','verify-away') }
    if ($InteractionOnly) { $modes = @('interact') }
    foreach ($mode in $modes) {
        $frames = if ($mode -like 'verify*') { 800 } else { 2450 }
        $env:DC2_BACK_TEST = $mode
        if ($FullBag -and $mode -eq 'save') { $env:DC2_BACK_FULL='1' }
        else { Remove-Item Env:DC2_BACK_FULL -ErrorAction SilentlyContinue }
        $target = "dungeon:${Stage}:$Floor"
        $inputLines = @('30 cross','40','185 l2','340','430 l2','540','600 cross','610','720 cross','730','840 cross','850')
        if ($mode -eq 'interact') {
            $frames = 1790
            # Collect the drop, cancel, try the normal key, then choose the second key and return.
            $inputLines = @('30 cross','40','265 l2','390','920 square','921','1000 circle','1005',
                '1100 square','1101','1180 cross','1185','1300 square','1301','1370 right','1375',
                '1420 cross','1425','1620 square','1621')
        }
        if ($mode -eq 'gate') { $frames = 800 }
        if ($mode -eq 'verify') { $inputLines = @('30 cross','40','340 l2','440') }
        $slot = if ($mode -like '*away') { 'away' } else { $mode }
        if ($mode -eq 'verify') { $slot = 'save' }
        $profile = "$d/$slot"
        if ($mode -like 'verify*') {
            $target = 'title'
            $env:DC2_BACK_TEST='verify'
            if ($mode -eq 'verify-away') {
                $inputLines = @('340 l2','440','780 l2','890')
                $frames = 1100
            }
            $env:DC2_LAUNCH_SAVE = (Get-ChildItem "$profile/saves/*.json" |
                Where-Object Name -NotMatch 'auto' | Select-Object -First 1).Name
        } else {
            New-Item -ItemType Directory -Path $profile -Force | Out-Null
            Remove-Item Env:DC2_LAUNCH_SAVE -ErrorAction SilentlyContinue
        }
        if ($mode -in 'save','away') {
            $inputLines += @('970 cross','980','1120 l2','1240','1630 l2','1720','2100 l2','2200')
        }
        Set-Content "$d/schedule.input" $inputLines -Encoding ascii
        $log = "$d/$mode.log"
        & ./darkchronicle-raster-build.exe --offscreen --window 640x360 --jump $target --fast-load `
            --run-dir "$d" --save "$profile" --data "$Data" --input "$d/schedule.input" `
            --seed $Seed --frames $frames --screenshot "$d/$mode.png" --skip-events 2>&1 | Out-File $log -Encoding utf8
        $rc = $LASTEXITCODE
        $lines = Get-Content $log
        $lines | Where-Object { $_ -match 'launcher:|wood |floor-snapshot' }
        if ($rc -or $lines -match 'wood FAIL|floor-snapshot FAIL') { throw "Replay failed in $mode" }
        if ($mode -eq 'interact') {
            $events = @($lines -match '^gate selection |^gate action |^area switched ')
            $events
            if ($lines -notcontains 'wood key carrier defeated' -or $lines -notcontains 'wood gate=Back Room Key' -or
                $events.Count -ne 7 -or $events[0] -ne 'gate selection 0' -or
                $events[1] -notmatch '^gate selection 3[34][0-9]$|^gate selection 35[01]$' -or
                $events[2] -ne 'gate selection 429' -or
                $events[3] -ne 'gate action enter' -or $events[4] -notmatch '^area switched back=1 ' -or
                $events[5] -ne 'gate action return' -or $events[6] -notmatch '^area switched back=0 ') {
                throw 'Square interaction failed'
            }
        } elseif ($mode -eq 'gate') {
            if ($lines -notcontains 'wood PASS gate' -or $lines -match '^wood state=2 ') { throw 'Gate distance' }
        } elseif ($mode -like 'verify*') {
            if (!($lines -match "floor-snapshot resumed stage=$Stage floor=$Floor matched=1 campaign=1 rng=1") -or
                $lines -notcontains 'wood PASS revisit' -or $lines -notcontains 'wood PASS loaded gate') {
                throw "Manual save did not resume both sides in $mode"
            }
            if ($mode -eq 'verify-away' -and $lines -notcontains 'wood PASS resumed cleared room') { throw 'Guard state lost' }
            if ((Get-FileHash "$profile/saves/autosave.json").Hash -ne $arrival) { throw 'Autosave changed on reload' }
        } else {
            foreach ($check in @('wood PASS locked tile','wood arrival saved','wood PASS payout','wood rejected repeated claim','wood PASS revisit')) {
                if ($lines -notcontains $check) { throw "Missing $check" }
            }
            if (@($lines -match '^wood PASS return=').Count -ne 2) { throw 'Missing round trip' }
            if ($FullBag -and $mode -eq 'save' -and !($lines -match 'wood blocked full bag|wood merging existing stack')) { throw 'Bag check missing' }
            $arrival = (Get-FileHash "$profile/saves/autosave.json").Hash
        }
    }
} finally {
    if ($lock) { $lock.Dispose() }
    Pop-Location
    Get-ChildItem Env:DC2_* | Remove-Item
    foreach ($name in $old.Keys) { Set-Item "Env:$name" $old[$name] }
}
