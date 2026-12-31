# Windows playtest updates

The distribution target is [Peaap/ChronicleTwo-Releases](https://github.com/Peaap/ChronicleTwo-Releases/releases). The updater checks public releases anonymously. Distribute a complete ZIP directly for private tests. Keep the game, engine and SDK repositories private. Never include GitHub credentials, game imports, profiles or a private signing key in a release.

## Release verification

Normal development pushes use [local WSL validation](../pc-build/README.md#local-validation). To run the full hosted build manually, select **Actions → Private CI → Run workflow** on `windows-native`. Publishing a release in the private source repository also runs the full workflow.

Public playtests live in a different repository. The `-Publish` path uses [check-release-ci.ps1](check-release-ci.ps1) before packaging. It checks that the clean checkout matches the private branch tip, reuses a successful run for that commit or waits for an active one, and otherwise dispatches Private CI. A failure, cancellation or commit mismatch blocks publication. Local candidate builds stay offline. Keep the existing GitHub CLI login with access to both repos on the workstation. The public repo needs no private source credentials.

## Prepare a release

1. Follow the [version rules](../../CHANGELOG.md#versioning). Add the new version to the beginning of [releases.json](Updater/releases.json) before building so the client embeds the right notes. Check it against the published tags and update the game and playtest changelogs.
2. Build and test the Windows-native game. The packager reads the staged runtime from the sibling windows-native-build folder and publishes the helper self-contained.
3. From the source checkout run `pwsh -File tools/windows/package-playtest.ps1`. Run under the Windows account that owns the non-exportable CNG signing key `ChronicleTwo.Playtest.Release.v1`. The pinned public key in Updater/Updates.cs must match. This workstation script expects the local SDL, FFmpeg and .NET notices at the paths in the script. Review the dependency versions when upgrading them.
4. Check the output ZIP in the project parent folder and the component archives under the printed staging directory. Run the launcher from the fresh unpacked copy. Verify first install, play and a disposable update. The manifest covers the runtime files, including the launcher. SHA256SUMS.txt covers the full ZIP.
5. For a manual upload, keep the same checkout and verify Private CI before publishing those exact artifacts. After authorization, run the check and upload in PowerShell 7. Set the staging directory to the value from step 3.

```powershell
$ErrorActionPreference = 'Stop'
& ./tools/windows/check-release-ci.ps1
$version = (Get-Content -Raw tools/windows/Updater/releases.json | ConvertFrom-Json)[0].version
$stage = '../windows-native-build/launcher-check/release-REPLACE_WITH_RUN_ID'
$zip = "../Chronicle-Two-Windows-$version-Playtest.zip"
$files = @(Get-ChildItem "$stage/release" -File | ForEach-Object FullName) + @($zip)
gh release create "v$version" --repo Peaap/ChronicleTwo-Releases --prerelease --title "Chronicle Two for Windows v$version" --notes-file "$stage/notes.md" @files
```

Use --latest instead of --prerelease for a stable version. For a previously unbuilt version the packager's -Publish option builds and uploads in one step. Existing ZIPs are protected against replacement.

## Player behavior

Open DarkChronicle.Launcher.exe or your existing shortcut. The original filename now starts Home directly. Information → Updates checks public GitHub Releases without credentials. Choose Manage to select Stable, Playtest or Experimental. Stable sees production releases. Playtest also sees previews. Experimental sees all three. Choosing a channel never downgrades a newer installation automatically. Offline play stays available.

A newer verified release shows a sealed-letter banner in the game. The notice appears for seven seconds of visible time in towns or on the floor selection map. Active dungeon floors and their pause menus suppress both the notice and update shortcut. On the title screen and town pause menu, click the banner or use the displayed shortcut. Square opens it on the title menu. Select (Touchpad on PS5) opens it on the pause menu. Save before confirming. Cancel is selected initially, and updating does not force an autosave.

The game owns the menus and runs checks and transfers through a self-contained Windows helper. Download starts staging. Install and a second confirmation request a restart after a clean exit. Closing normally discards uninstalled staging. Manage → Restore prepares the previous version offline. Back up saves first. Restoring program files leaves newer save data in place, which an older build may be unable to read.

The update helper verifies the signed manifest and checks the installed files. It downloads affected components only, builds a complete staging copy alongside the installation, and verifies it before swapping files. Keep free space for the staged files and a previous installation. The Game directory is managed. Store custom packs in the per-user GeoraMod folder beside data.zip. Use Home → GeoraMod → Import legacy datapacks before creating that folder on a previous installation.

The helper backs up Game, START HERE.txt, release.json and the launcher into a .ct-previous-* folder. After an interrupted replacement, reopen DarkChronicle.Launcher.exe to recover. Keep the .ct-* directories until recovery finishes. Player saves and settings live under %LOCALAPPDATA%\chronicletwo\playtest. The native update copies loose Game files forward and stops on conflicts. The initial WPF migration leaves conflicting originals in its backup. Keep user mods outside Game.

Profile → Title music opens the optional MEGA link in a browser. Extract the Title folder and use Import local folder. The game checks the three Duhemsounds recordings and adds missing tracks to playtest\soundtrack\home. Fading Consciousness in M4A requires Windows Media Foundation. Reopen Home to rescan the playlist. The ZIP excludes the music.

## Local migration and restart checks

Build a local candidate with `pwsh -File tools/windows/package-playtest.ps1 -StageName R9-stage -Candidate`. Supply the extracted older signed game directory, the candidate's release directory, a disposable copy of a playtest profile and the path to imported data.zip.

```powershell
pwsh -File tools/windows/test-unified-update.ps1 -OldInstallation $old -ReleaseDirectory $feed -ProfileCopy $copy -Data $data
```

For the real swapchain test, install pywin32 and psutil on Windows. Set `$candidate` to the unpacked candidate directory containing DarkChronicle.Launcher.exe and `$out` to a disposable output directory.

```powershell
python -B tools/windows/test-windowed-update.py --client $candidate --feed $feed --data $data --out $out
```

This test damages a copy of START HERE.txt, requests repair, opens a private desktop without switching to it, waits for the helper to acknowledge the running game, closes its SDL window, and checks for a new process reporting current. Keep the candidate and output directories separate.

The migration script retains its isolated fixture in the temporary directory. It exercises the old swap, interrupted native replacement, repeated recovery, manual rollback, upgrade and offscreen process handoff. The test feed uses the same signature and file checks as GitHub. Clear DC2_UPDATE_SOURCE for normal play.

The manifest signature is separate from Windows Authenticode. Keep the original signing account and machine available. To rotate keys, publish a bridge launcher signed with the old key before retiring it. Losing the key requires a new full installation for trust in another key.
