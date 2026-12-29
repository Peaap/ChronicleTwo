param(
    [int]$Seed = 1234,
    [ValidateRange(0,6)][int]$Stage = 1,
    [ValidateRange(1,99)][int]$Floor = 4,
    [switch]$Boss,
    [ValidateRange(0,2)][int]$Tier = 0,
    [ValidateRange(0,4)][int]$Rule = 0,
    [ValidateSet('win','ko','retreat','timeout','violation')][string]$Outcome='win',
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
    $d=Join-Path $PWD ('launcher-check/trial-'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path "$d/saves" -Force | Out-Null
    @{preset='Enhanced'} |
        ConvertTo-Json | Set-Content "$d/balance.json" -Encoding ascii
    Set-Content "$d/config.json" '{"game":{"dialogue_auto_advance":true,"autosave":true,"skip_intro":true},"video":{"interpolation":false,"vsync":false}}' -Encoding ascii
    $d
    $env:DC2_BACK_TEST='trial'
    $inputs = @('30 cross','40','300 r2','310')
    if ($Boss) {
        $env:DC2_TRIAL_BOSS='1'
        $inputs += @('380 r2','390')
    }
    if ($Outcome -eq 'violation' -and !$Rule) { throw 'Choose a rule to violate' }
    if ($Outcome -ne 'win') { $env:DC2_TRIAL_OUTCOME=$Outcome }
    $at = 396
    foreach ($button in (@('l1') * $Tier + @('up') * $Rule)) {
        $inputs += @("$at $button", "$($at+4)")
        $at += 8
    }
    if ($Boss -and $Outcome -eq 'timeout') {throw 'Only Rush has a time limit'}
    $inputs += @('450 l2','550')
    if ($Outcome -in 'win','retreat') { $inputs += @('1370 l2','1470') }
    Set-Content "$d/schedule.input" $inputs -Encoding ascii
    & ./darkchronicle-raster-build.exe --offscreen --window 640x360 --jump "dungeon:$($Stage):$Floor" --fast-load --run-dir "$d" --save "$d/saves" --data "$Data" --input "$d/schedule.input" --seed $Seed --frames 2450 --screenshot "$d/final.png" --skip-events 2>&1 | Out-File "$d/run.log" -Encoding utf8
    $rc = $LASTEXITCODE
    $lines = Get-Content "$d/run.log"
    $lines | Where-Object { $_ -match 'trial |wood |floor-snapshot|SYS_SCRIPT' }
    if ($Outcome -ne 'win') {
        if ($rc -or $lines -match 'trial FAIL|wood FAIL|floor-snapshot FAIL' -or $lines -notcontains 'trial PASS rollback') { throw 'Rollback failed' }
        return
    }
    if ($rc -or $lines -match 'trial FAIL|wood FAIL|floor-snapshot FAIL' -or
        !($lines -match 'trial PASS return=2')) { throw "Trial replay failed" }
    $json=Get-Content "$d/saves/saves/autosave.json" -Raw | ConvertFrom-Json -AsHashtable
    $key = if ($Boss) { 'trial.halloween' } else { "trial.rush.$Stage.$Floor" }
    if ($Tier -or $Rule) { $key += ".$Tier.$Rule" }
    if ($Tier -eq 2 -and $Rule -gt 0 -and $json.pc.progression.data["$key.crest"] -ne 1) { throw 'Missing challenge crest' }
    $points = 4 * (1 + $Tier + [int]($Rule -gt 0))
    if ($json.pc.progression.data["$key.synthesis"] -ne $points) { throw "Wrong synthesis reward for $key" }
    if ($json.pc.progression.data[$key] -le 0 -or $json.pc.progression.data[$key] -gt 100) { throw 'Best time was not retained' }
} finally {
    if ($lock) { $lock.Dispose() }
    Pop-Location
    Get-ChildItem Env:DC2_* | Remove-Item
    foreach ($name in $old.Keys) { Set-Item "Env:$name" $old[$name] }
}
