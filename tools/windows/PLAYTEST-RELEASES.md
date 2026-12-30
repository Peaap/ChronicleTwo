# Windows playtest updates

The distribution target is [Peaap/ChronicleTwo-Releases](https://github.com/Peaap/ChronicleTwo-Releases/releases). While it is private, distribute the complete ZIP to authorized testers. The launcher checks GitHub without credentials and cannot retrieve private releases. Keep the two source repositories private. Never include GitHub credentials, game imports, profiles or a private signing key in a release.

## Prepare a release

1. Build and test the Windows-native game. The packager reads the staged runtime from the sibling windows-native-build folder and publishes the launcher self-contained.
2. Add the new version at the beginning of Launcher/releases.json. Use a higher version such as 0.1.0-preview.3, 0.1.0-experimental.4 or 0.1.0. Use unique numbers, including across preview and experimental channels.
3. From the source checkout run `pwsh -File tools/windows/package-playtest.ps1`. Run under the Windows account that owns the non-exportable CNG signing key `ChronicleTwo.Playtest.Release.v1`. The pinned public key in Launcher/Updates.cs must match. This workstation script expects the local SDL, FFmpeg and .NET notices at the paths in the script. Review the dependency versions when upgrading them.
4. Check the output ZIP in the project parent folder and the component archives under the printed staging directory. Run the launcher from the fresh unpacked copy. Verify first install, play and a disposable update. The manifest covers the runtime files, including the launcher. SHA256SUMS.txt covers the full ZIP.
5. After authorization, publish those exact artifacts with the GitHub CLI in PowerShell 7. Set the version and staging directory to the values from step 3.

```powershell
$version = '0.1.0-preview.3'
$stage = '../windows-native-build/launcher-check/release-REPLACE_WITH_RUN_ID'
$zip = "../Chronicle-Two-Windows-$version-Playtest.zip"
$files = @(Get-ChildItem "$stage/release" -File | ForEach-Object FullName) + @($zip)
gh release create "v$version" --repo Peaap/ChronicleTwo-Releases --prerelease --title "Chronicle Two for Windows v$version" --notes-file "$stage/notes.md" @files
```

Use --latest instead of --prerelease for a stable version. For a previously unbuilt version the packager's -Publish option builds and uploads in one step. Existing ZIPs are protected against replacement.

## Player behavior

The packaged launcher checks public GitHub Releases without credentials. Stable sees production releases. Playtest also sees previews. Experimental sees all three. Choosing a channel never downgrades a newer installation automatically. Offline play stays available.

A newer verified release shows a sealed-letter banner in the game. The notice appears for seven seconds of visible time in towns or on the floor selection map. Active dungeon floors and their pause menus suppress both the notice and update shortcut. On the title screen and town pause menu, click the banner or use the displayed shortcut. Square opens it on the title menu. Select (Touchpad on PS5) opens it on the pause menu. Save before confirming. Cancel is selected initially, and updating does not force an autosave.

The packaged launcher shares a version label and request state with its own child through a per-launch Windows memory mapping. When close-on-play is selected, the launcher window hides while the check is pending or an update is available. It waits for a clean exit and an explicit request before using Update and play. A changed plan requires review in Updates. Offline launches, same-version repairs and development builds do not show a banner. There is no additional polling of GitHub during gameplay.

The launcher verifies the signed manifest and checks the installed files. It downloads affected components only, builds a complete staging copy alongside the installation, and verifies it before swapping files. Keep free space for the staged files and a previous installation. The Game directory is managed. Store custom packs in the per-user datapacks folder.

The helper backs up Game, START HERE.txt, release.json and the launcher into a .ct-previous-* folder. Update errors during the swap trigger a reverse move. If power is lost during replacement, recover the previous files from that folder or extract a fresh release into a new directory. Player saves and settings live outside the installation under %LOCALAPPDATA%\chronicletwo\playtest.

The manifest signature is separate from Windows Authenticode. Keep the original signing account and machine available. To rotate keys, publish a bridge launcher signed with the old key before retiring it. Losing the key requires a new full installation for trust in another key.
