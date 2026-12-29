param(
    [string]$PlaytestScript = (Join-Path $PSScriptRoot '../pc-build/launch_windows_native.ps1'),
    [string]$Artwork,
    [switch]$Check
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationFramework

[xml]$layout = @'
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        Title="Chronicle Two" Width="1000" Height="600" MinWidth="720" MinHeight="440"
        WindowStartupLocation="CenterScreen" Background="#F5F0E2" Foreground="#25372C">
    <Window.Resources>
        <Style TargetType="Button">
            <Setter Property="Padding" Value="14,7"/>
            <Setter Property="MinHeight" Value="34"/>
            <Setter Property="Background" Value="#E7E5D6"/>
            <Setter Property="Foreground" Value="#25372C"/>
            <Setter Property="BorderBrush" Value="#A4AF96"/>
        </Style>
    </Window.Resources>
    <TabControl x:Name="Pages" Background="#F5F0E2" BorderThickness="0" Padding="0">
    <TabItem Header="_Play" Padding="22,8">
    <Grid Background="#AEBCA0" ClipToBounds="True">
        <Viewbox Stretch="UniformToFill">
            <Canvas Width="1000" Height="520" Background="#C7CDB0">
                <Path Fill="#A3AD8C" Data="M0,160 L140,62 300,140 440,57 590,128 770,35 1000,114 V520 H0 Z"/>
                <Path Fill="#849578" Data="M0,220 L157,138 325,226 510,155 690,227 855,135 1000,198 V520 H0 Z"/>
                <Path Fill="#ADB68D" Data="M0,260 Q200,142 418,300 T1000,225 V520 H0 Z"/>
                <Path Stroke="#739C9C" StrokeThickness="45" Data="M1010,285 C790,230 750,387 563,359 S245,265 -10,470"/>
                <Path Stroke="#DFCE9E" StrokeThickness="6" Data="M1010,324 C790,269 744,436 548,400 S225,308 -10,500"/>
            </Canvas>
        </Viewbox>
        <Image x:Name="Panorama" Stretch="UniformToFill"/>
        <Border Background="#DFF5F0E2" CornerRadius="4" Width="460" Padding="34"
                Margin="38" HorizontalAlignment="Left" VerticalAlignment="Center">
            <StackPanel>
                <TextBlock x:Name="Heading" Text="Chronicle Two" FontFamily="Georgia" FontSize="46"/>
                <TextBlock x:Name="Description" Text="Dark Chronicle PC Port" FontSize="16"
                           TextWrapping="Wrap" Margin="0,9,0,22"/>
                <TextBlock x:Name="SelectedDisc" TextWrapping="Wrap" Margin="0,0,0,12" Visibility="Collapsed"/>
                <ProgressBar x:Name="SetupProgress" IsIndeterminate="True" Height="6"
                             Margin="0,0,0,14" Visibility="Collapsed"/>
                <Button x:Name="Play" Content="_Play" Height="54" Background="#245037"
                        Foreground="White" FontSize="20" FontWeight="SemiBold"/>
                <Button x:Name="Back" Content="_Back" HorizontalAlignment="Left"
                        Margin="0,8,0,0" Visibility="Collapsed"/>
                <TextBlock x:Name="LaunchStatus" TextWrapping="Wrap" Margin="0,12,0,0"/>
            </StackPanel>
        </Border>
    </Grid>
    </TabItem>
    <TabItem Header="Game _Data" Padding="22,8">
        <StackPanel Margin="38">
            <TextBlock Text="Game Data" FontFamily="Georgia" FontSize="32"/>
            <TextBlock x:Name="DataStatus" Margin="0,14,0,8" TextWrapping="Wrap"/>
            <TextBlock x:Name="DataPath" TextWrapping="Wrap" Margin="0,0,0,20"/>
            <Button x:Name="OpenData" Content="Open Data _Folder" HorizontalAlignment="Left"/>
        </StackPanel>
    </TabItem>
    <TabItem Header="_Support" Padding="22,8">
        <StackPanel Margin="38">
            <TextBlock Text="Support" FontFamily="Georgia" FontSize="32"/>
            <TextBlock x:Name="ProfilePath" TextWrapping="Wrap" Margin="0,14,0,20"/>
            <WrapPanel>
                <Button x:Name="OpenLogs" Content="Open _Logs" Margin="0,0,12,0"/>
                <Button x:Name="OpenProfile" Content="Open _Profile"/>
                <Button x:Name="OpenSetupLog" Content="Open Setup Log" Margin="12,0,0,0"/>
            </WrapPanel>
            <TextBlock x:Name="SupportStatus" TextWrapping="Wrap" Margin="0,12,0,0"/>
        </StackPanel>
    </TabItem>
    </TabControl>
</Window>
'@

$reader = [System.Xml.XmlNodeReader]::new($layout)
try {
    $window = [Windows.Markup.XamlReader]::Load($reader)
} finally {
    $reader.Close()
}

$play = $window.FindName('Play')
$logs = $window.FindName('OpenLogs')
$dataStatus = $window.FindName('DataStatus')
$launchStatus = $window.FindName('LaunchStatus')
$playtestRoot = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$profile = Join-Path $playtestRoot 'windows-native-profile'
$dataRoot = Join-Path $env:LOCALAPPDATA 'chronicletwo'
$playtestExe = Join-Path $playtestRoot 'windows-native-build\darkchronicle-raster.exe'
$extractor = Join-Path $playtestRoot 'windows-native-build\dc2data.exe'
$setupLog = Join-Path $dataRoot 'launcher-setup.log'
$setupErrorLog = Join-Path $dataRoot 'launcher-setup-errors.log'
$requiredData = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../../tools/kazarov/data_version.json') -Raw | ConvertFrom-Json
$window.FindName('DataPath').Text = Join-Path $dataRoot 'data'
$window.FindName('ProfilePath').Text = $profile
$openData = $window.FindName('OpenData')
$openData.IsEnabled = Test-Path -LiteralPath $dataRoot -PathType Container
$openData.Add_Click({ Invoke-Item -LiteralPath $dataRoot })
if ($Artwork) {
    $artPath = (Resolve-Path -LiteralPath $Artwork).ProviderPath
    $window.FindName('Panorama').Source = [Windows.Media.Imaging.BitmapImage]::new([Uri]::new($artPath))
}

$heading = $window.FindName('Heading')
$description = $window.FindName('Description')
$selectedDisc = $window.FindName('SelectedDisc')
$progress = $window.FindName('SetupProgress')
$back = $window.FindName('Back')
$script:disc = $null
$script:extraction = $null

function Test-GameData {
    try {
        $marker = Get-Content -LiteralPath (Join-Path $dataRoot 'data.json') -Raw | ConvertFrom-Json
        return ($marker.data_version -eq $requiredData.data_version -and
            ((Test-Path -LiteralPath (Join-Path $dataRoot 'data.zip') -PathType Leaf) -or
             (Test-Path -LiteralPath (Join-Path $dataRoot 'data') -PathType Container)))
    } catch {
        return $false
    }
}

function Show-LauncherScreen([string]$Screen, [string]$Message = '') {
    $script:screen = $Screen
    $launchStatus.Text = $Message
    $heading.FontSize = 46
    $selectedDisc.Visibility = 'Collapsed'
    $progress.Visibility = 'Collapsed'
    $back.Visibility = 'Collapsed'
    $play.IsEnabled = $true
    $openData.IsEnabled = Test-Path -LiteralPath $dataRoot -PathType Container
    $dataStatus.Text = if (Test-GameData) { 'Game data ready' } else { 'Game data needs setup' }

    switch ($Screen) {
        'Home' {
            $heading.Text = 'Chronicle Two'
            $description.Text = 'Dark Chronicle PC Port | Native 60 Hz'
            $play.Content = '_Play'
        }
        'Welcome' {
            $heading.Text = 'Welcome to Chronicle Two'
            $heading.FontSize = 38
            $description.Text = 'Set up the PC port using your Dark Chronicle disc image. Your game data is prepared locally.'
            $play.Content = 'Choose _Disc Image'
        }
        'Disc' {
            $heading.Text = 'Prepare your game'
            $description.Text = 'Chronicle Two will extract the assets needed to play.'
            $selectedDisc.Text = $script:disc
            $selectedDisc.Visibility = 'Visible'
            $back.Visibility = 'Visible'
            $play.Content = '_Prepare Game'
        }
        'Preparing' {
            $heading.Text = 'Preparing your game'
            $description.Text = 'Extracting game data. This may take several minutes.'
            $progress.Visibility = 'Visible'
            $play.Content = 'Preparing...'
            $play.IsEnabled = $false
        }
        'Ready' {
            $heading.Text = 'Ready to play'
            $description.Text = 'Your game data is prepared.'
            $play.Content = '_Play'
        }
        'Playing' {
            $heading.Text = 'Chronicle Two'
            $description.Text = 'The native 60 Hz playtest is running.'
            $play.Content = 'Playing'
            $play.IsEnabled = $false
        }
    }
}

$runningTimer = [Windows.Threading.DispatcherTimer]::new()
$runningTimer.Interval = [TimeSpan]::FromSeconds(1)
$runningTimer.Add_Tick({
    if ($null -ne $script:extraction) {
        if (!$script:extraction.HasExited) { return }
        $runningTimer.Stop()
        $exitCode = $script:extraction.ExitCode
        $script:extraction.Dispose()
        $script:extraction = $null
        if ($exitCode -eq 0 -and (Test-GameData)) {
            Show-LauncherScreen 'Ready'
        } else {
            Show-LauncherScreen 'Disc' "Setup did not complete (exit $exitCode). See the setup log under Support."
        }
        return
    }
    $running = (Get-Process -Name 'darkchronicle-raster' -ErrorAction SilentlyContinue).Path -contains $playtestExe
    if (!$running) {
        $runningTimer.Stop()
        Show-LauncherScreen 'Home'
    }
})

$back.Add_Click({ Show-LauncherScreen 'Welcome' })
$play.Add_Click({
    try {
        switch ($script:screen) {
            'Welcome' {
                $picker = [Microsoft.Win32.OpenFileDialog]::new()
                $picker.Title = 'Choose your Dark Chronicle disc image'
                $picker.Filter = 'Disc images (*.iso)|*.iso'
                if ($picker.ShowDialog($window)) {
                    $script:disc = $picker.FileName
                    Show-LauncherScreen 'Disc'
                }
            }
            'Disc' {
                New-Item -ItemType Directory -Path $dataRoot -Force | Out-Null
                $output = Join-Path $dataRoot 'data'
                $script:extraction = Start-Process -FilePath $extractor -WindowStyle Hidden -PassThru `
                    -WorkingDirectory (Split-Path -Parent $extractor) `
                    -ArgumentList @('extract', ('"{0}"' -f $script:disc), ('"{0}"' -f $output)) `
                    -RedirectStandardOutput $setupLog -RedirectStandardError $setupErrorLog
                Show-LauncherScreen 'Preparing'
                $runningTimer.Start()
            }
            { $_ -in 'Home', 'Ready' } {
                if (!(Test-GameData)) {
                    Show-LauncherScreen 'Welcome'
                    return
                }
                & $PlaytestScript
                Show-LauncherScreen 'Playing'
                $runningTimer.Start()
            }
        }
    } catch {
        $launchStatus.Text = $_.Exception.Message
    }
})

$supportStatus = $window.FindName('SupportStatus')
$window.FindName('OpenSetupLog').Add_Click({
    $path = $setupLog
    if ((Test-Path -LiteralPath $setupErrorLog -PathType Leaf) -and (Get-Item -LiteralPath $setupErrorLog).Length) {
        $path = $setupErrorLog
    }
    if (Test-Path -LiteralPath $path -PathType Leaf) {
        Start-Process notepad.exe -ArgumentList ('"{0}"' -f $path)
    } else {
        $supportStatus.Text = 'A setup log will appear after you prepare the game.'
    }
})
$window.FindName('OpenProfile').Add_Click({
    if (Test-Path -LiteralPath $profile -PathType Container) {
        Invoke-Item -LiteralPath $profile
    } else {
        $supportStatus.Text = 'The playtest profile will be created when you play.'
    }
})
$logs.Add_Click({
    $logPath = Join-Path $profile 'logs'
    if (Test-Path -LiteralPath $logPath -PathType Container) {
        Invoke-Item -LiteralPath $logPath
    } elseif (Test-Path -LiteralPath $profile -PathType Container) {
        Invoke-Item -LiteralPath $profile
    } else {
        $supportStatus.Text = 'The playtest profile will be created when you play.'
    }
})

$window.Add_Closing({
    param($sender, $eventArgs)
    if ($null -ne $script:extraction -and !$script:extraction.HasExited) {
        $eventArgs.Cancel = $true
        $launchStatus.Text = 'Keep the launcher open while game data is being prepared.'
    }
})

if (Test-GameData) {
    Show-LauncherScreen 'Home'
    if ((Get-Process -Name 'darkchronicle-raster' -ErrorAction SilentlyContinue).Path -contains $playtestExe) {
        Show-LauncherScreen 'Playing'
        $runningTimer.Start()
    }
} else {
    Show-LauncherScreen 'Welcome'
}

if ($Check) {
    "Loaded $script:screen"
    return
}

try {
    $null = $window.ShowDialog()
} finally {
    $runningTimer.Stop()
}
