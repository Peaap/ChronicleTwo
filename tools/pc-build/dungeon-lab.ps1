param(
    [ValidateRange(1,7)][int]$Floor = 1,
    [string]$Replay,
    [switch]$Latest,
    [switch]$Offscreen,
    [switch]$Invincible,
    [string]$InputScript,
    [ValidateRange(0,1000000)][int]$Frames = 0,
    [string]$Data = "$env:LOCALAPPDATA\chronicletwo\data.zip"
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$build = Join-Path $root 'windows-native-build'
$exe = Join-Path $build 'darkchronicle-raster-build.exe'
$lab = Join-Path $root 'Development\Dungeon Lab'
if (!(Test-Path -LiteralPath $exe) -or !(Test-Path -LiteralPath $Data)) { throw 'Build or game data missing' }
if ($Latest) {
    $file = Get-ChildItem -LiteralPath $lab -Filter 'actions.dcl' -File -Recurse |
        Where-Object Length -gt 16 | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (!$file) { throw 'No dungeon recording found' }
    $Replay = $file.FullName
}
if ($Replay -and $InputScript) { throw 'Choose a replay or an input script' }
if ($InputScript) { $InputScript = (Resolve-Path -LiteralPath $InputScript).Path }
if ($Offscreen -and !$Replay -and (!$InputScript -or !$Frames)) { throw 'Offscreen mode requires a replay or bounded input script' }
$run = Join-Path $lab ((Get-Date -Format 'yyyyMMdd-HHmmss-fff') + $(if ($Replay) {'-replay'} else {'-record'}))
New-Item -ItemType Directory -Path $run | Out-Null
$old = @{}
Get-ChildItem Env:DC2_* | ForEach-Object { $old[$_.Name] = $_.Value }
Push-Location -LiteralPath $build
try {
    Get-ChildItem Env:DC2_* | Remove-Item
    $env:DC2_NATIVE_60 = '1'
    $env:DC2_DUNGEON_LAB = '1'
    if ($Replay) {
        $env:DC2_LAB_PLAY = (Resolve-Path -LiteralPath $Replay).Path
        $source = Split-Path -Parent $env:DC2_LAB_PLAY
        $meta = Get-Content -Raw -LiteralPath (Join-Path $source 'session.json') | ConvertFrom-Json
        # Recordings made before equipment profiles used the chapter 1 setup.
        $env:DC2_LAB_LOADOUT = if ($meta.loadout -in @('progressive-v1','progressive-v2')) { $meta.loadout } elseif (!$meta.loadout) { 'legacy' } else { throw 'Unknown lab equipment version' }
        $Floor = $meta.floor
        $Invincible = [bool]$meta.invincible
        Copy-Item -LiteralPath (Join-Path $source 'initial.json') -Destination (Join-Path $run 'config.json')
    } else {
        $env:DC2_LAB_LOADOUT = 'progressive-v2'
        $env:DC2_LAB_RECORD = Join-Path $run 'actions.dcl'
        $config = @{game=@{autosave=$false;monster_density=0;auto_use_event_item=$false};video=@{interpolation=$false;show_fps=$true}}
        $profile = Join-Path $root 'windows-native-profile\config.json'
        if (Test-Path -LiteralPath $profile) {
            $settings = Get-Content -Raw -LiteralPath $profile | ConvertFrom-Json
            if ($settings.input) { $config.input = $settings.input }
        }
        [IO.File]::WriteAllText((Join-Path $run 'initial.json'),($config | ConvertTo-Json -Depth 30))
        Copy-Item -LiteralPath (Join-Path $run 'initial.json') -Destination (Join-Path $run 'config.json')
        @{floor=$Floor;loadout='progressive-v2';seed=1234;invincible=[bool]$Invincible;build=(Get-Item -LiteralPath $exe).LastWriteTimeUtc.ToString('o')} |
            ConvertTo-Json | Set-Content -LiteralPath (Join-Path $run 'session.json')
    }
    $opts = @('--run-dir',$run,'--save',(Join-Path $run 'saves'),'--data',$Data,'--fast-load','--skip-events',
              '--jump',("dungeon:{0}:{1}" -f ($Floor-1), $(if ($Floor -eq 1) {3} else {1})), '--seed','1234','--window','1280x720')
    if ($InputScript) { $opts += @('--input',$InputScript) }
    if ($Frames) { $opts += @('--frames',"$Frames") }
    if ($Invincible) { $opts += '--invincible' }
    if ($Offscreen) { $opts += '--offscreen' }
    Write-Host "Dungeon Lab  $run"
    $log = Join-Path $run 'game.log'
    $ErrorActionPreference = 'Continue'
    & $exe @opts > (Join-Path $run 'stdout.log') 2> $log
    $result = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    Select-String -LiteralPath $log -Pattern 'lab (arsenal|ready|kit|ridepod|wave|replay|expected|load failed)' | ForEach-Object { Write-Host $_.Line }
    if ($result -ne 0) { throw "Lab exited with code $result. See $log" }
    if (!$Replay -and !(Test-Path -LiteralPath $env:DC2_LAB_RECORD)) { throw "No input captured before leaving the lab. See $log" }
    if ($Replay -and !(Select-String -LiteralPath $log -Pattern 'lab replay complete' -Quiet)) { throw "Incomplete playback. See $log" }
} finally {
    Pop-Location
    Get-ChildItem Env:DC2_* | Remove-Item
    foreach ($name in $old.Keys) { Set-Item "Env:$name" $old[$name] }
}
