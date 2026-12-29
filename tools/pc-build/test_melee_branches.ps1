# Hit the same seeded target with matching raw stats, no elements and no innate abilities.
param(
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
    $env:DC2_NATIVE_60='1'
    $env:DC2_TIMING_REPLAY='combat'
    $env:DC2_GAMEPLAY_STATS='1'
    $root=Join-Path $PWD ('launcher-check/melee-'+[guid]::NewGuid().ToString('N'))
    $root
    $results = @{}
    foreach ($preset in 'Original','Enhanced') {
        foreach ($branch in 'wrench','hammer') {
            $env:DC2_TEST_MELEE=$branch
            $dir="$root/$preset-$branch"
            New-Item -ItemType Directory "$dir/saves" -Force | Out-Null
            Set-Content "$dir/config.json" '{"game":{"autosave":false},"video":{"interpolation":false,"vsync":false}}' -Encoding ascii
            Set-Content "$dir/balance.json" (@{preset=$preset}|ConvertTo-Json) -Encoding ascii
            Set-Content "$dir/schedule.input" "8 cross`n18`n" -Encoding ascii
            & ./darkchronicle-raster-build.exe --offscreen --window 640x360 --jump dungeon:3:1 --fast-load `
                --run-dir "$dir" --save "$dir/saves" --data "$Data" --input "$dir/schedule.input" `
                --seed 1234 --frames 300 --input-fields --skip-events --invincible *> "$dir/load.log"
            if ($LASTEXITCODE) { throw "Replay failed in $dir" }
            $events = Import-Csv "$dir/saves/gameplay-stats/*.csv"
            $hit = $events | Where-Object event -eq monster_hp_lost | Select-Object -First 1
            $wear = $events | Where-Object event -eq wear | Select-Object -First 1
            $id = if ($branch -eq 'wrench') { 4 } else { 6 }
            $attack = if ($preset -eq 'Original') { 60 } elseif ($branch -eq 'wrench') { 75 } else { 57 }
            if (!(Select-String -Path "$dir/load.log" -SimpleMatch "melee-test id=$id attack=$attack durability=40" -Quiet)) {
                throw "Unexpected effective stats in $dir"
            }
            if (!$hit -or !$wear -or $hit.preset -ne $preset -or $hit.item -ne $id -or $wear.item -ne $id) {
                throw "Missing first hit or wrong gear in $dir"
            }
            $row=[pscustomobject]@{Preset=$preset;Branch=$branch;Monster=$hit.monster;Damage=[double]$hit.amount;Wear=[double]$wear.amount}
            $results["$preset-$branch"]=$row
            $row
        }
    }
    $a=$results['Original-wrench']
    $b=$results['Original-hammer']
    $w=$results['Enhanced-wrench']
    $h=$results['Enhanced-hammer']
    # Original first-hit damage differs between weapon types even at matching ATK.
    if (@($results.Values.Monster|Sort-Object -Unique).Count -ne 1 -or $w.Damage -le $h.Damage -or
        $a.Wear -ne $b.Wear -or $w.Damage -le $a.Damage -or $h.Damage -ge $b.Damage -or
        [Math]::Abs($w.Wear-1.25*$a.Wear) -gt 0.001 -or [Math]::Abs($h.Wear-0.75*$b.Wear) -gt 0.001) {
        throw 'First-hit branch comparison failed'
    }
    'PASS matched target, damage and wear'
} finally {
    if ($lock) { $lock.Dispose() }
    Get-ChildItem Env:DC2_* | Remove-Item
    foreach ($key in $old.Keys) { Set-Item "Env:$key" $old[$key] }
    Pop-Location
}
