#requires -Version 7.3
[CmdletBinding()]
param([switch]$Publish, [string]$CoordinatorPack)
$ErrorActionPreference="Stop"
Set-StrictMode -Version Latest
$repo='Peaap/ChronicleTwo-Releases'
$release=(Get-Content "$PSScriptRoot/Launcher/releases.json" -Raw | ConvertFrom-Json)[0]
$version=$release.version
if($version -notmatch '^\d+\.\d+\.\d+(-(preview|experimental)\.\d+)?$'){throw 'Unexpected version'}
Push-Location (Resolve-Path "$PSScriptRoot/../..")
try {
$b=(Resolve-Path ../windows-native-build).Path
$tmp=Join-Path $b ("launcher-check/release-"+[Guid]::NewGuid().ToString('N'))
$out="$tmp/Chronicle Two"
$game="$out/Game"
$zip=Join-Path (Resolve-Path ..).Path "Chronicle-Two-Windows-$version-Playtest.zip"
$dist="$tmp/release"
New-Item -ItemType Directory -Path $dist -Force | Out-Null
Write-Host "Packaging in $tmp"
$keyName="ChronicleTwo.Playtest.Release.v1"
$key=[Security.Cryptography.CngKey]::Open($keyName)
$signer=[Security.Cryptography.ECDsaCng]::new($key)
$public=[Convert]::ToBase64String($signer.ExportSubjectPublicKeyInfo())
if(!(Select-String -Path tools/windows/Launcher/Updates.cs -SimpleMatch $public -Quiet)){throw 'Signing key does not match the launcher'}
dotnet publish tools/windows/Launcher/DarkChronicle.Launcher.csproj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:Version=$version -p:IncludeSourceRevisionInInformationalVersion=false -p:DebugType=None --nologo --artifacts-path "$tmp/obj" -o "$tmp/published"
if($LASTEXITCODE){throw 'Cannot publish launcher'}
$lock=[IO.File]::Open("$b/.kazarov-build.lock",'OpenOrCreate','ReadWrite','None')
try {
if(Test-Path $zip){throw "Destination already exists"}
$licenses="$game/Notices"
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
Copy-Item "$tmp/published/DarkChronicle.Launcher.exe" $out
Copy-Item "$tmp/published/Fonts/*.txt" $licenses
Copy-Item tools/kazarov/data_version.json $game
Copy-Item tools/kazarov/LICENSE "$licenses/Kazarov.txt"
Copy-Item ../ct-build-deps/sdl/SDL3-3.4.22/LICENSE.txt "$licenses/SDL3.txt"
Copy-Item ../ct-build-deps/ffmpeg-source/ffmpeg-9.0.2/COPYING.LGPLv2.1 "$licenses/FFmpeg-LGPL.txt"
Copy-Item ../ct-build-deps/ffmpeg-source/ffmpeg-9.0.2/LICENSE.md "$licenses/FFmpeg.md"
Copy-Item "$HOME/.nuget/packages/microsoft.netcore.app.runtime.win-x64/10.0.14/THIRD-PARTY-NOTICES.TXT" $licenses
Copy-Item "$HOME/.nuget/packages/microsoft.netcore.app.runtime.win-x64/10.0.14/LICENSE.TXT" "$licenses/DotNet.txt"
Copy-Item "$HOME/.nuget/packages/microsoft.windowsdesktop.app.runtime.win-x64/10.0.14/LICENSE" "$licenses/WindowsDesktop.txt"
$z=[IO.Compression.ZipFile]::OpenRead("$b/assets/data.zip")
try {if(!$z.Entries.Count -or @($z.Entries | Where-Object {$_.FullName -notmatch '^gameplay/.+\.json$' -or $_.FullName.Contains('..')}).Count){throw 'unexpected gameplay seed'}}finally{$z.Dispose()}
$keys=(Get-Content "$b/staged.json" -Raw|ConvertFrom-Json -AsHashtable).Keys
foreach($name in $keys){
    if($name -notmatch '^((dc2data|ffmpeg)\.exe|[\w.+-]+\.dll|[\w.-]+license[^/]*\.txt|assets/data\.zip|scripts/.+\.luau|fonts/[^/]+|glyphs/[^/]+\.(png|json)|ui/(game-menus\.json|menu-backdrop\.(png|json))|notifications/(autosave|update)\.png)$'){continue}
    if($name.Contains('..') -or $name.Contains('\')){throw $name}
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName("$game/$name"))
    [IO.File]::Copy("$b/$name","$game/$name",$true)
}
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
    '{"schema_version":1,"load_order":["Rose Scout"]}' | Set-Content "$game/Extras/datapacks.json" -Encoding ascii
    $extraInstructions=@'
Optional coordinator model
Close the game and launcher. Open %LOCALAPPDATA%\chronicletwo\datapacks
in Explorer, creating the folder if needed. Copy Rose Scout.zip from
Game\Extras into that folder. Leave the inner ZIP compressed.
For a fresh install, also copy Game\Extras\datapacks.json there.
If you already have datapacks.json, keep it and add "Rose Scout" to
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
3. Select Set up and choose your own European PAL Dark Chronicle ISO
   (SCES-51190). Wait for the import to finish. A US Dark Cloud 2 ISO
   is not supported. If matching data is already installed, skip this step.
4. Select Play. Choose Title screen on the Saves tab to start fresh.

Updates
Open Updates in the launcher and choose the Playtest channel.
You can also extract the new ZIP into a fresh folder.
Back up saves before switching versions. Updates replace the Game folder.
Keep custom texture packs in the datapacks folder, outside Game.
The previous installation stays in a .ct-previous-* folder for rollback.
Release page: https://github.com/Peaap/ChronicleTwo-Releases/releases

Use Windows x64 with a Vulkan 1.4 graphics driver. No build tools or
separate .NET installation are needed. This preview is unsigned.
Native 60 Hz is on by default with interpolation off. Gameplay defaults
to Enhanced. Try Original on the Gameplay tab for the earlier balance.

Your files
Paste %LOCALAPPDATA%\chronicletwo into File Explorer.
Game data and datapacks are shared with other Chronicle Two installations.
Saves are under playtest\saves\saves. Use Back up saves before updates.
Settings and logs live under playtest. A failed import writes launcher-setup.log.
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
foreach($required in 'Game/scripts/mainchr/max.luau','Game/scripts/mainchr/monica.luau','Game/assets/data.zip','Game/SDL3.dll','Game/vulkan-1.dll','Game/dc2data.exe','Game/ffmpeg.exe','Game/ui/game-menus.json','Game/discord_partner_sdk.dll','Game/Discord-LICENSE.txt'){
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
    "**Existing installation** — Back up saves, close the game, and select Updates in the launcher. Choose the Playtest channel and install the update."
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
