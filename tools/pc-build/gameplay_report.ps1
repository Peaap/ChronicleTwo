# Summarize a single developer session. Replay elapsed time is wall time, not simulated play time.
param([Parameter(Mandatory)][string]$Path,
      [ValidateSet('Visits','Session','Weapons','Damage','Upgrades')][string]$View='Visits',
      [switch]$RealTime)
$ErrorActionPreference = 'Stop'
$events = @(Import-Csv -LiteralPath $Path)
if (!$events.Count -or $events[0].event -ne 'session_start') { throw 'Expected a gameplay statistics session.' }
if (@($events | Where-Object event -eq 'session_start').Count -ne 1) { throw 'Select one session at a time.' }
function Measure-GameplayReward([object[]]$Rows, [string]$Name) {
    $sum = 0.0
    foreach ($row in $Rows) {
        if ($row.event -eq $Name) {
            $sum += [double]::Parse($row.amount, [Globalization.CultureInfo]::InvariantCulture)
        }
    }
    return $sum
}
$complete = $events[-1].event -eq 'session_end'
if (!$complete) { Write-Warning 'Incomplete session. Rates are unavailable and open visits are excluded.' }
if ($View -eq 'Session') {
    $seconds = [long]$events[-1].elapsed_ms / 1000
    $canRate = $complete -and $RealTime -and $seconds -gt 0
    $fp = Measure-GameplayReward $events 'fp'
    $medals = Measure-GameplayReward $events 'spheda_medal'
    $wins = Measure-GameplayReward $events 'spheda_win'
    $losses = Measure-GameplayReward $events 'spheda_loss'
    [pscustomobject]@{
        Preset=$events[0].preset
        Complete=$complete
        WallSeconds=$seconds
        Visits=Measure-GameplayReward $events 'floor_enter'
        Cleared=Measure-GameplayReward $events 'floor_clear'
        Deaths=Measure-GameplayReward $events 'death'
        WeaponABS=Measure-GameplayReward $events 'weapon_abs'
        LevelEvents=@($events | Where-Object event -eq 'weapon_level').Count
        BuildUps=Measure-GameplayReward $events 'build_up'
        FP=$fp
        SphedaAttemptsEnded=$wins+$losses
        SphedaRetries=Measure-GameplayReward $events 'spheda_retry'
        Wins=$wins
        Losses=$losses
        ReturnsWithStrokesLeft=Measure-GameplayReward $events 'spheda_unfinished'
        Medals=$medals
        FPPerSessionHour=if ($canRate -and $fp) { [Math]::Round($fp*3600/$seconds,2) }
        MedalsPerSessionHour=if ($canRate -and ($wins+$losses) -gt 0) { [Math]::Round($medals*3600/$seconds,2) }
    }
    return
}
if ($View -eq 'Damage') {
    $events | Where-Object event -eq 'monster_hp_lost' | Group-Object item,level,monster | ForEach-Object {
        $rows = $_.Group
        $hp = Measure-GameplayReward $rows 'monster_hp_lost'
        [pscustomobject]@{
            Weapon=$rows[0].item
            Level=$rows[0].level
            Monster=$rows[0].monster
            DamagingHits=$rows.Count
            MonsterHpLost=$hp
            AverageDamage=[Math]::Round($hp/$rows.Count,2)
        }
    }
    return
}
if ($View -eq 'Weapons') {
    $events | Where-Object { [int]$_.item -gt 0 -and $_.event -ne 'fp' } | Group-Object item | ForEach-Object {
        $rows = $_.Group
        [pscustomobject]@{
            Weapon=[int]$_.Name
            ABS=Measure-GameplayReward $rows 'weapon_abs'
            Wear=Measure-GameplayReward $rows 'wear'
            Repairs=Measure-GameplayReward $rows 'repair_used'
            Levels=@($rows | Where-Object event -eq 'weapon_level').Count
            FusionEarned=Measure-GameplayReward $rows 'fusion_gained'
            FusionSpent=Measure-GameplayReward $rows 'fusion_spent'
            SpecialistBonus=Measure-GameplayReward $rows 'specialist_fusion'
            DamagingHits=@($rows | Where-Object event -eq 'monster_hp_lost').Count
            MonsterHpLost=Measure-GameplayReward $rows 'monster_hp_lost'
            LethalHits=Measure-GameplayReward $rows 'lethal_hit'
        }
    }
    return
}
if ($View -eq 'Upgrades') {
    $previous = $null
    foreach ($row in $events) {
        if ($row.event -ne 'build_up') { continue }
        [pscustomobject]@{
            From=$row.item
            To=$row.target
            SessionSeconds=[long]$row.elapsed_ms/1000
            SecondsSinceLastBuildUp=if ($null -ne $previous) { ([long]$row.elapsed_ms-$previous)/1000 }
        }
        $previous=[long]$row.elapsed_ms
    }
    return
}
$visit = $null
foreach ($row in $events) {
    if ($row.event -eq 'floor_enter') {
        $visit = [Collections.Generic.List[object]]::new()
    }
    if ($null -eq $visit) { continue }
    $visit.Add($row)
    if ($row.event -ne 'floor_exit') { continue }
    $clear = $visit | Where-Object event -eq 'floor_clear' | Select-Object -First 1
    [pscustomobject]@{
        Preset = $row.preset
        Dungeon = $row.stage
        Floor = $row.floor
        CompanionAtEntry = $visit[0].companion
        Cleared = $null -ne $clear
        ClearSeconds = if ($clear) { ([long]$clear.elapsed_ms - [long]$visit[0].elapsed_ms) / 1000 }
        Deaths = Measure-GameplayReward $visit 'death'
        Wins = Measure-GameplayReward $visit 'spheda_win'
        Losses = Measure-GameplayReward $visit 'spheda_loss'
        SphedaRetries = Measure-GameplayReward $visit 'spheda_retry'
        ReturnsWithStrokesLeft = Measure-GameplayReward $visit 'spheda_unfinished'
        WallSeconds = ([long]$row.elapsed_ms - [long]$visit[0].elapsed_ms) / 1000
        WeaponABS = Measure-GameplayReward $visit 'weapon_abs'
        LevelEvents = @($visit | Where-Object event -eq 'weapon_level').Count
        Wear = Measure-GameplayReward $visit 'wear'
        MonsterHpLost = Measure-GameplayReward $visit 'monster_hp_lost'
        FP = Measure-GameplayReward $visit 'fp'
        StrokesConsumed = Measure-GameplayReward $visit 'spheda_strokes_consumed'
        HitKOs = Measure-GameplayReward $visit 'hit_ko'
    }
    $visit = $null
}
if ('floor_enter' -notin $events.event) { Write-Warning 'No controllable dungeon floor recorded.' }
