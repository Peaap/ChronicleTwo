param(
    [string]$Build = "$PSScriptRoot/../../../windows-native-build",
    [string]$Data = "$env:LOCALAPPDATA/chronicletwo/data.zip"
)
$ErrorActionPreference = 'Stop'
$original = @{}
Get-ChildItem Env:DC2_* | ForEach-Object { $original[$_.Name] = $_.Value }
Push-Location -LiteralPath $Build
try {
    Get-ChildItem Env:DC2_* | Remove-Item
    $env:DC2_NATIVE_60 = '1'
    foreach ($case in @(
        @{train='blackstone'; town=10; car='s07'; station=2; platform='s02'},
        @{train='ixion'; town=54; car='s38'; station=3; platform='s04'}
    )) {
        $env:DC2_TIMING_REPLAY = "train-$($case.train)"
        $dir = Join-Path $env:TEMP ("ct-train-" + [guid]::NewGuid().ToString("N"))
        New-Item -ItemType Directory -Path $dir | Out-Null
        Set-Content "$dir/config.json" '{"game":{"autosave":false},"video":{"interpolation":false,"vsync":false}}' -Encoding ascii
        # Open World Map, move left twice, board, then walk to the usable door.
        Set-Content "$dir/route.input" @(
            '300 triangle','304','415 down','419','435 down','439','455 down','459',
            '480 cross','484','650 left','654','682 left','686','730 cross','734',
            '820 cross','824','1060 255 128 128 128','1134','1140 cross','1144'
        ) -Encoding ascii
        & ./darkchronicle-raster-build.exe --offscreen --window 800x450 --jump "town:$($case.town)" --fast-load --run-dir $dir --save "$dir/saves" --data $Data --input "$dir/route.input" --seed 1234 --frames 1370 --skip-events --invincible --screenshot "$dir/platform.png" 2>&1 | Out-File "$dir/log"
        $log = Get-Content "$dir/log" -Raw
        $board = $log.IndexOf("$($case.car)_1.luau")
        if ($LASTEXITCODE -ne 0 -or $board -lt 0 -or
            $log.LastIndexOf("$($case.platform).json") -le $board -or
            !$log.Contains("station_id=$($case.station),train_id=1,lr_id=1")) {
            throw "Train round trip failed at $dir"
        }
        Write-Output "PASS $($case.train) car 1 to $($case.platform) $dir"
    }
} finally {
    Get-ChildItem Env:DC2_* | Remove-Item
    foreach ($key in $original.Keys) { Set-Item "Env:$key" $original[$key] }
    Pop-Location
}
