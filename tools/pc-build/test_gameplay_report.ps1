# A deterministic one-hour fixture. Contains a reward outside the dungeon and one uncleared visit.
$ErrorActionPreference = 'Stop'
$path = [IO.Path]::GetTempFileName()
try {
    @'
elapsed_ms,preset,stage,floor,event,amount,item,companion,monster,level,target
0,Enhanced,-1,-1,session_start,1,-1,-1,-1,-1,-1
1000,Enhanced,-1,-1,fp,50,302,-1,-1,-1,-1
2000,Enhanced,1,4,floor_enter,1,-1,3,-1,-1,-1
2500,Enhanced,1,4,weapon_abs,3,1,-1,-1,-1,-1
2600,Enhanced,1,4,monster_hp_lost,7,1,-1,18,0,-1
2700,Enhanced,1,4,monster_hp_lost,4,1,-1,18,0,-1
2800,Enhanced,1,4,lethal_hit,1,1,-1,18,0,-1
3000,Enhanced,1,4,build_up,1,1,-1,-1,-1,2
4000,Enhanced,1,4,build_up,1,2,-1,-1,-1,3
5000,Enhanced,1,4,floor_clear,1,-1,-1,-1,-1,-1
5500,Enhanced,1,4,spheda_unfinished,1,-1,-1,-1,-1,-1
5600,Enhanced,1,4,spheda_loss,1,-1,-1,-1,-1,-1
5700,Enhanced,1,4,spheda_retry,1,-1,-1,-1,-1,-1
6000,Enhanced,1,4,spheda_win,1,-1,-1,-1,-1,-1
6100,Enhanced,1,4,spheda_medal,1,-1,-1,-1,-1,-1
7000,Enhanced,1,4,floor_exit,1,-1,-1,-1,-1,-1
8000,Enhanced,1,5,floor_enter,1,-1,-1,-1,-1,-1
9000,Enhanced,1,5,death,1,-1,-1,-1,-1,-1
9500,Enhanced,1,5,floor_exit,1,-1,-1,-1,-1,-1
3600000,Enhanced,-1,-1,session_end,1,-1,-1,-1,-1,-1
'@ | Set-Content -LiteralPath $path -Encoding ascii
    $report = Join-Path $PSScriptRoot 'gameplay_report.ps1'
    $visits = @(& $report $path)
    if ($visits.Count -ne 2 -or $visits[0].ClearSeconds -ne 3 -or $visits[1].Cleared -or
        $null -ne $visits[1].ClearSeconds -or $visits[1].Deaths -ne 1) { throw 'Clear vs exit' }
    $session = & $report $path -View Session -RealTime
    if ($session.FPPerSessionHour -ne 50 -or $session.MedalsPerSessionHour -ne 1 -or
        $session.SphedaAttemptsEnded -ne 2 -or $session.SphedaRetries -ne 1 -or
        $session.ReturnsWithStrokesLeft -ne 1) { throw 'Reward attribution' }
    if ($null -ne (& $report $path -View Session).FPPerSessionHour) { throw 'Rate on replay' }
    $damage = & $report $path -View Damage
    if ($damage.AverageDamage -ne 5.5 -or $damage.Monster -ne 18) { throw 'Damage grouping' }
    $weapons = @(& $report $path -View Weapons)
    if ($weapons.Count -ne 2 -or $weapons[0].ABS -ne 3 -or $weapons[0].LethalHits -ne 1) { throw 'Weapon attribution' }
    $upgrades = @(& $report $path -View Upgrades)
    if ($upgrades[1].SecondsSinceLastBuildUp -ne 1 -or $upgrades[1].To -ne 3) { throw 'Upgrade interval' }
    (Get-Content -LiteralPath $path | Select-Object -SkipLast 1) | Set-Content -LiteralPath $path -Encoding ascii
    $partial = & $report $path -View Session -RealTime
    if ($partial.Complete -or $null -ne $partial.FPPerSessionHour) { throw 'Rate on incomplete log' }
    'PASS all five gameplay report views and partial session'
} finally {
    Remove-Item -LiteralPath $path
}
