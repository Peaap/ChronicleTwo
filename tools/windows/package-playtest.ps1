#requires -Version 7.3
[CmdletBinding()]
param([switch]$Publish, [string]$CoordinatorPack, [string]$StageName, [switch]$Candidate)
$ErrorActionPreference="Stop"
Set-StrictMode -Version Latest
$repo='Peaap/ChronicleTwo-Releases'
$release=(Get-Content "$PSScriptRoot/Updater/releases.json" -Raw | ConvertFrom-Json)[0]
$version=$release.version
if($version -notmatch '^\d+\.\d+\.\d+(-(preview|experimental)\.\d+)?$'){throw 'Unexpected version'}
Push-Location (Resolve-Path "$PSScriptRoot/../..")
try {
$b=(Resolve-Path ../windows-native-build).Path
$tmp=Join-Path $b ("launcher-check/release-"+[Guid]::NewGuid().ToString('N'))
if ($StageName) {
    if ($StageName -notmatch '^[a-zA-Z0-9-]+-stage$') {throw 'Invalid stage'}
    $b=(Resolve-Path "$b/$StageName").Path
}
$out="$tmp/Chronicle Two"
$game="$out/Game"
$zip=Join-Path (Resolve-Path ..).Path "Chronicle-Two-Windows-$version-Playtest.zip"
$dist="$tmp/release"
if ($Candidate) {
    if ($Publish) {throw 'Local candidates cannot publish'}
    $zip=Join-Path $tmp ([IO.Path]::GetFileName($zip))
}
if ($Publish) {
    if (Test-Path -LiteralPath $zip) {throw 'Destination already exists'}
    & "$PSScriptRoot/check-release-ci.ps1"
}
New-Item -ItemType Directory -Path $dist -Force | Out-Null
Write-Host "Packaging in $tmp"
$keyName="ChronicleTwo.Playtest.Release.v1"
$key=[Security.Cryptography.CngKey]::Open($keyName)
$signer=[Security.Cryptography.ECDsaCng]::new($key)
$public=[Convert]::ToBase64String($signer.ExportSubjectPublicKeyInfo())
if(!(Select-String -Path tools/windows/Updater/Updates.cs -SimpleMatch $public -Quiet)){throw 'Signing key does not match the launcher'}
dotnet publish tools/windows/Updater/Updater.csproj -c Release -p:Version=$version -p:IncludeSourceRevisionInInformationalVersion=false -p:DebugType=None --nologo --artifacts-path "$tmp/obj" -o "$tmp/published"
if($LASTEXITCODE){throw 'Cannot publish launcher'}
$lock=[IO.File]::Open("$b/.kazarov-build.lock",'OpenOrCreate','ReadWrite','None')
try {
if(Test-Path $zip){throw "Destination already exists"}
$licenses="$game/Notices"
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
Copy-Item "$tmp/published/DarkChronicle.Launcher.exe" $out
@{version=$version;schema=1}|ConvertTo-Json|Set-Content "$game/unified.json" -Encoding utf8NoBOM
Copy-Item tools/kazarov/data_version.json $game
Copy-Item tools/kazarov/LICENSE "$licenses/Kazarov.txt"
Copy-Item ../ct-build-deps/sdl/SDL3-3.4.22/LICENSE.txt "$licenses/SDL3.txt"
Copy-Item ../ct-build-deps/ffmpeg-source/ffmpeg-9.0.2/COPYING.LGPLv2.1 "$licenses/FFmpeg-LGPL.txt"
Copy-Item ../ct-build-deps/ffmpeg-source/ffmpeg-9.0.2/LICENSE.md "$licenses/FFmpeg.md"
$assets=Get-ChildItem "$tmp/obj" -Recurse -Filter project.assets.json | Select-Object -First 1
$runtimeInfo=(Get-Content $assets.FullName -Raw | ConvertFrom-Json -AsHashtable).project.frameworks.Values.downloadDependencies |
    Where-Object {$_.name -eq 'Microsoft.NETCore.App.Runtime.win-x64'} | Select-Object -First 1
if (!$runtimeInfo -or $runtimeInfo.version -notmatch '^\[(\d+\.\d+\.\d+),') {throw 'Missing .NET runtime notices'}
$runtime="microsoft.netcore.app.runtime.win-x64/$($Matches[1])"
Copy-Item "$HOME/.nuget/packages/$runtime/THIRD-PARTY-NOTICES.TXT" $licenses
Copy-Item "$HOME/.nuget/packages/$runtime/LICENSE.TXT" "$licenses/DotNet.txt"
$z=[IO.Compression.ZipFile]::OpenRead("$b/assets/data.zip")
try {if(!$z.Entries.Count -or @($z.Entries | Where-Object {$_.FullName -notmatch '^gameplay/.+\.json$' -or $_.FullName.Contains('..')}).Count){throw 'unexpected gameplay seed'}}finally{$z.Dispose()}
$keys=(Get-Content "$b/staged.json" -Raw|ConvertFrom-Json -AsHashtable).Keys
foreach($name in $keys){
    if($name -eq "Luau-LICENSE.txt"){continue}
    if($name -notmatch '^((dc2data|ffmpeg)\.exe|[\w.+-]+\.dll|[\w.-]+license[^/]*\.txt|assets/data\.zip|scripts/.+\.seq|fonts/[^/]+|glyphs/[^/]+\.(png|json)|ui/(game-menus\.json|menu-backdrop\.(png|json))|notifications/(autosave|update|chronicle2|georamod)\.png)$'){continue}
    if($name.Contains('..') -or $name.Contains('\')){throw $name}
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName("$game/$name"))
    [IO.File]::Copy("$b/$name","$game/$name",$true)
}
python -B tools/georamod/catalog.py --database "$tmp/catalog.sqlite" --output "$game/assets/mod-catalog"
if($LASTEXITCODE){throw 'Catalog build failed'}
$extraInstructions=''
if($CoordinatorPack){
    $pack=[IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $CoordinatorPack).Path)
    try {
        $names=$pack.Entries.FullName
        if($names.Count -ne 13 -or ($names|Sort-Object -Unique).Count -ne 13 -or
           @($names|Where-Object {$_ -cnotmatch '^(textures/chara/scout_[0-8]\.png|chara/expedition\.(bin|gltf|game\.json)|gameplay/chara/expedition\.character\.json)$'}).Count){
            throw 'Unexpected coordinator pack contents'
        }
    } finally { $pack.Dispose() }
    New-Item -ItemType Directory "$game/Extras" | Out-Null
    Copy-Item -LiteralPath $CoordinatorPack -Destination "$game/Extras/Rose Scout.zip"
    '{"schema_version":1,"load_order":["Rose Scout"]}' | Set-Content "$game/Extras/mods.json" -Encoding ascii
    $extraInstructions=@'
Optional coordinator model
If you have legacy packs, first use Home > GeoraMod > Import legacy datapacks.
Close the game. Open %LOCALAPPDATA%\chronicletwo\playtest\GeoraMod
in Explorer, creating the folder if needed. Copy Rose Scout.zip from
Game\Extras into that folder. Leave the inner ZIP compressed.
For a fresh install, also copy Game\Extras\mods.json there.
If you already have mods.json, keep it and add "Rose Scout" to
its load_order array. Without the pack, the game uses a fallback model.
'@
}
Copy-Item "$b/darkchronicle-raster-build.exe" "$game/darkchronicle-raster.exe"
@'
CHRONICLE TWO   /   WINDOWS x64   /   VERSION
Windows playtest

Getting started
1. Extract the whole ZIP to a folder such as Documents\Chronicle Two.
2. Open DarkChronicle.Launcher.exe. Keep the Game folder alongside it.
3. Choose Import PAL disc image and select your European Dark Chronicle ISO
   (SCES-51190). Wait for the import to finish. A US Dark Cloud 2 ISO
   is not supported. If matching data is already installed, skip this step.
4. Select Continue on Home for your saves or New Game to start fresh.

Updates
Open Information on Home, then Updates. Manage changes the channel
or prepares a previous version. Download first, then confirm Install.
If an update is interrupted, reopen DarkChronicle.Launcher.exe.
You can also extract the new ZIP into a fresh folder.
Back up saves before switching versions. Updates replace the Game folder.
Keep custom content under %LOCALAPPDATA%\chronicletwo\playtest, outside Game.
The previous installation stays in a .ct-previous-* folder for rollback.
Release page: https://github.com/Peaap/ChronicleTwo-Releases/releases

Use Windows x64 with a Vulkan 1.4 graphics driver. No build tools or
separate .NET installation are needed. This preview is unsigned.
Native 60 Hz is on by default with interpolation off. Gameplay defaults
to Enhanced. Choose Original in Gameplay for the earlier balance.

What's new
Open Information > Release Notes for the full list of changes.
Use Home > GeoraMod > Mod Browser to install a mod. Installed mods start
disabled. Enable a mod in Mods and choose Apply & Restart to review it.
Use Home > GeoraMod to review local mods, adjust settings and check
for conflicts. Custom mods and music are separate from this download.

Your files
Paste %LOCALAPPDATA%\chronicletwo into File Explorer.
Only imported game data is shared with the development build.
Copy older GeoraMod packs and mods.json to playtest\GeoraMod before loading
a modded save. Texture-only ZIPs or folders containing textures/*.png can go
in playtest\TexturePacks. Both folders use playtest\GeoraMod\mods.json.
Use unique pack names across both folders. Keep mixed packs in GeoraMod.
Saves are under playtest\saves\saves. Choose Profile to back up saves.
Optional music: open Profile > Title music, download and extract the Title
folder from MEGA, then choose Import local folder. Reopen Home for playback.
Keep the whole playtest folder, including imports and game-data.json.
Keep the original ZIP for sharing. Never send your ISO or extracted data.

EXTRA_INSTRUCTIONS
Reporting problems
Include the preview version, area or floor, what happened, steps to reproduce,
your controller and GPU, and a screenshot if possible. Check logs for private
paths before sharing them. This build is for testing. Keep a backup of saves.

Thanks to TheMoonPeople, the Chronicle Two and Kazarov contributors, and
Peap for the Windows fork. Original game by LEVEL-5, published by Sony
Computer Entertainment. Unofficial fan project. No retail disc data included.
https://github.com/TheMoonPeople/ChronicleTwo
See Game\Notices, Game\fonts and the license files in Game.
'@.Replace('VERSION',$version).Replace('EXTRA_INSTRUCTIONS',$extraInstructions) | Set-Content -LiteralPath "$out/START HERE.txt" -Encoding ascii

} finally { $lock.Dispose() }
$groups=@{}
foreach($file in Get-ChildItem -LiteralPath $out -Recurse -File | Sort-Object FullName){
    $path=[IO.Path]::GetRelativePath($out,$file.FullName).Replace('\','/')
    $group=switch -Regex ($path) {
        '^Game/scripts/' {'scripts'; break}
        '^Game/assets/' {'gameplay'; break}
        '^Game/(ui|glyphs|fonts|notifications)/' {'interface'; break}
        '^Game/darkchronicle-raster.exe$' {'game'; break}
        '^Game/dc2data.exe$' {'importer'; break}
        '^Game/' {'runtime'; break}
        default {'launcher'}
    }
    if(!$groups.ContainsKey($group)){$groups[$group]=[Collections.Generic.List[object]]::new()}
    $groups[$group].Add([ordered]@{path=$path; size=$file.Length; hash=(Get-FileHash -LiteralPath $file.FullName).Hash})
}
foreach($required in 'Game/scripts/mainchr/max.seq','Game/scripts/mainchr/monica.seq','Game/assets/data.zip','Game/notifications/chronicle2.png','Game/notifications/georamod.png','Game/soft_oal.dll','Game/OpenAL-Soft-LICENSE.txt','Game/WAMR-LICENSE.txt','Game/SDL3.dll','Game/vulkan-1.dll','Game/dc2data.exe','Game/ffmpeg.exe','Game/ui/game-menus.json','Game/discord_partner_sdk.dll','Game/Discord-LICENSE.txt'){
    if(!(Test-Path -LiteralPath "$out/$required")){throw "Missing $required"}
}
$parts=foreach($group in $groups.Keys | Sort-Object){
    $asset="$dist/$group.zip"
    $archive=[IO.Compression.ZipFile]::Open($asset,'Create')
    try {
        foreach($file in $groups[$group]){
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,"$out/$($file.path)",$file.path,[IO.Compression.CompressionLevel]::Fastest)
        }
    } finally { $archive.Dispose() }
    [ordered]@{name="$group.zip";size=(Get-Item $asset).Length;hash=(Get-FileHash $asset).Hash;files=$groups[$group]}
}
$payload=[Text.Encoding]::UTF8.GetBytes(([ordered]@{format=1;version=$version;notes=$release.highlights;parts=@($parts)}|ConvertTo-Json -Depth 10 -Compress))
$signature=$signer.SignData($payload,[Security.Cryptography.HashAlgorithmName]::SHA256)
@{payload=[Convert]::ToBase64String($payload);signature=[Convert]::ToBase64String($signature)}|ConvertTo-Json -Compress|Set-Content "$dist/release.json" -Encoding utf8NoBOM
Copy-Item "$dist/release.json" $out
[IO.Compression.ZipFile]::CreateFromDirectory($out,$zip,[IO.Compression.CompressionLevel]::Fastest,$true)
$sha=(Get-FileHash $zip).Hash
"$sha  $([IO.Path]::GetFileName($zip))"|Set-Content "$dist/SHA256SUMS.txt" -Encoding ascii
[IO.Compression.ZipFile]::ExtractToDirectory($zip,"$tmp/unpacked")
$notes=@(
    "Windows x64 playtest v$version"
    ""
    "**New installation** — Download the [full playtest ZIP](https://github.com/$repo/releases/download/v$version/$([IO.Path]::GetFileName($zip))). Extract it and run DarkChronicle.Launcher.exe. Supply your own European PAL Dark Chronicle ISO (SCES-51190)."
    ""
    "**Existing installation** — Back up saves and use Updates in the old launcher or Information and Updates on Home. Choose the Playtest channel."
    ""
    "The smaller archives and release.json are for automatic updates. GitHub's source downloads contain no game."
    ""
    "### Changes"
    foreach($section in $release.sections.PSObject.Properties){
        ""
        "#### $($section.Name)"
        foreach($line in $section.Value){ "- $line" }
    }
    ""
    "Full ZIP SHA-256  $sha"
    ""
    "Unofficial fan project based on [Chronicle Two](https://github.com/TheMoonPeople/ChronicleTwo). No retail disc image included."
)
$notes|Set-Content "$tmp/notes.md" -Encoding utf8NoBOM
Write-Host "$zip  $sha"
if($Publish){
    $assets=@(Get-ChildItem $dist -File | ForEach-Object FullName)+@($zip)
    $flags=if($version.Contains('-')){'--prerelease'}else{'--latest'}
    gh release create "v$version" --repo $repo --title "Chronicle Two for Windows v$version" --notes-file "$tmp/notes.md" $flags @assets
    if($LASTEXITCODE){throw 'GitHub upload failed'}
}
} finally { Pop-Location }
