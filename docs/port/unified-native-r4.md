# R4 · Shared application services

## R4.1 · Profile ownership audit

The profile is the parent of PathsSaveRoot(). Keep the paths used by Windows builds and by --run-dir. A title visit must never create a replacement profile or rewrite a save to select it.

| Data | WPF path | Native authority | Apply point |
| --- | --- | --- | --- |
| config.json · video and audio | Pages.cs edits individual video fields | ConfigLoad, ConfigChange, DisplayApply and ApplyConfigChange | Live display, presentation and audio hooks. Stage renderer backend, DLSS and RT fields for restart |
| config.json · input | Pages.cs writes bindings | options/rows.cpp and options/screen.cpp, including capture and collision handling | Live via InputApplyGameConfig. An empty binding is an explicit unbind |
| balance.json | Gameplay.cs reads the embedded balance-presets.json | gameplay_balance.cpp uses the same catalog | Edit on Home for the upcoming campaign. Leave running campaigns alone |
| launcher.json | Profile.Preferences and GameStart | Native Home reads the language preference. Explicit launcher language wins at startup. Zero requests the selector, missing defaults to English in Home | Restart for language. Preserve slot, close, Discord and future properties |
| saves/saves | Profile.Slots parses headers independently | SaveSlotScan, SaveSlotRead, Control::Continue and campaign::Load | Recheck by filename on each request. Preserve manual, second card, autosave and NG+ |
| backups | Profile.Backup writes a ZIP of SaveDir | Kazarov stored ZIP writer, same directory layout | Explicit Home action |

The native menus share the existing config merge and binding editor. WPF remains a compatibility client until retirement. Content packs and updater state belong to R5 and R8. No save format migration is required.

## R4.2–R4.4 · Native Home

Enable `DC2_NATIVE_HOME=1` for development. The existing WPF executable and its startup arguments remain supported.

Press Start, confirm or click to open the original title menu. Cancel returns to the logo. Returning from a campaign goes directly to the buttons. The camera and water stay live behind the menu, including Options.

- **Options** opens the same PC editor as the pause menu. It uses the same display checks, input capture, unbind, reset and save hooks. Soundtrack selection takes effect on the next track, monster density on the next floor and the debug boot unlock on restart. See [apply timing](../../game/src/platform/player_profile.hpp).
- **Extras → Gameplay** uses [the game's balance resolver](../../game/src/platform/gameplay_balance.cpp). Cycle Enhanced, Original, Hardcore and Custom. Enter Custom rules to change FP, lure multiplier, ABS growth and overflow. Fast Fishing and Guaranteed Spheda remain independent. The first switch to Custom seeds the previous preset. Later switches reuse saved custom values. Changes take effect at Home before a campaign starts.
- **Extras → Profile** changes language for the next launch or backs up the entire save directory under the profile's backups folder. The ZIP contains paths relative to saves/saves. The game does not extract or restore ZIPs here. The native service rereads the latest preference document before changing language and preserves unrelated fields.
- **Continue** shows the slot, chapter, location, floor when applicable, play time and NG+ status from the save catalog. Confirming holds the selection in place and fades the menu and Home audio down over 0.6 seconds. The game rechecks the selected filename before starting the campaign. The first gameplay frames fade up over 0.85 seconds. The loading still is suppressed during this handoff. Disk and scene load time can extend the black interval.

### Live title tour

After six seconds without input on the fully visible start prompt or main Home menu, the overlay fades away over 0.75 seconds. The panorama continues with the music, without the logo, text, selection cursor or performance counter. A mouse movement, wheel step, mapped key, controller button or deliberate stick movement restores the same screen. Release the wake button before selecting a command. Save selection, settings, submenus, confirmations and failed-load notices stay visible.

The opening cave leads into 21 curated panoramas with animated visitors. Each shot lasts 12 seconds. The title owns the map and visitors without starting campaign scripts or advancing a save. Map loading runs synchronously under the scene fade. The logo and menus stay available while the background changes. The idle movie waits for a complete lap.

Each entry in `views` in `game/src/object/menu/title.cpp` sets a local dusk or night hour, camera framing and visitor activity. Balance Valley Station and Zelmite Mine retain their single light set. Jurak Mall uses its evening set directly. The park and mall use a cooler lighting adjustment in Home only. The matching `crowds` entry adds up to three conversations and four walking routes around the featured pair and optional passerby. Side coordinates start at the featured pair and increase toward the menu. Depth increases toward the camera. Walk start times are in seconds and speeds are in world units per second.

The five Georama scenes use temporary arrangements of native map parts. Home restores Sindain's lawn and Balance Valley's four platform surfaces before checking paths. `DressTown` places scenery after that check. Balance Valley uses the four anchors from `GroundBalance`, with a windmill and church on the far pair and houses on the near pair. The platforms stay level. The tour never loads or writes the player's Georama layout.

The title checks the floor and walls along each route at scene load and skips unsupported walks. The palace uses hand-placed groups on its level courtyard because that set has no walk mesh. Visitors use the title's own memory and texture blocks. They have no campaign AI or interaction prompts.

Home samples visitor poses every 60 Hz tick using half a town animation step. The camera, route positions and conversation cues use the shot clock. The accelerated tour test shortens that clock and checks the animation rate separately against a walking visitor in Palm Brinks.

Use `--tour` in the profile check below to run two accelerated laps. It checks distinct models, population on both laps, animation frames, walk motion and position changes, the return to an empty cave and unchanged save contents. In a disposable profile with `home.fixture` under the save root, `DC2_TITLE_VIEW=s02` starts at Sindain Station for framing checks.

### Optional Home background music

Put personal FLAC, Ogg Vorbis or WAV recordings directly in the active profile's `soundtrack/home/` folder. The first existing file among `soundtrack/home.flac`, `soundtrack/home.ogg` and `soundtrack/home.wav` also counts as one entry. A single recording always plays by itself.

Unified picks a random first track on startup and on each return from gameplay. Playback advances in sorted path order and wraps to the beginning. The next track decodes in the background and starts ten seconds before the current track ends. The two recordings crossfade at equal power, with the credit changing at the midpoint. The overlap is capped at one third of the shorter recording or the remaining time if decoding finishes late. A single file loops and unreadable files are skipped for that visit. The music draw is independent of the gameplay random seed.

Name a recording `Artist - Title.flac` to show the title and artist in the lower right after decoding succeeds. While Home is idle, each track change brings back just the credit. It fades in for half a second, holds for three seconds and fades out over one second. The menu stays asleep and looping a single song does not repeat the credit.

Only the Cave of Ancient Murals (`s19`) plays the original cave ambience. It fades with that shot, at 55% under a playing recording or full level without one. The playlist continues across locations and while the title UI is hidden. Both layers follow master volume and the transition out of Home. The credit follows the playing track. Keep personal recordings out of the build and release archives.

## R4.5 · Reproduce the checks

From the repository root on the provisioned WSL2 host, set `DC2_DATA` to the converted data directory beside data.zip. Set `DC2_R4_PROFILE_COPY` to a disposable profile copy containing config.json, balance.json, launcher.json and saves/saves. The optional compatibility test copies those inputs again before it makes changes.

~~~powershell
python.exe tools/pc-build/build_ct_wsl.py --stage-name R4-stage --jobs 8 --target darkchronicle --target darkchronicle_tests
$stage = (Resolve-Path ../windows-native-build/R4-stage).Path
$env:DC2_GAME_SRC = (Resolve-Path game/src).Path
$env:DC2_TEST_SAVE_COPIES = Join-Path $env:DC2_R4_PROFILE_COPY 'saves/saves'
$env:SDL_AUDIO_DRIVER = 'dummy'
Push-Location $stage
try {
    ./darkchronicle_tests.exe --gtest_filter="PlayerProfile.*:PlatformConfig.*:PcOptions.*:PcOptionsAudio.*:SaveSlotTest.*:SaveJson.*:SessionControl.*:DesktopUi.*:InputStickSettings.*:InputStartup.*:PlatformGamepadMap.*:CardsAndCollisions/SaveSlotImportTest.*:MenuMouseInput.*:DiscordPresence.RequiresOptIn"
} finally { Pop-Location }
python.exe -B tools/pc-build/test_profile_home.py --tour --build $stage --data $env:DC2_DATA
python.exe -B tools/pc-build/test_cold_campaigns.py --home --build $stage --data $env:DC2_DATA
~~~

The staging option reuses the WSL2 source mirror and existing build lock. It redirects the test executables, libraries and assets into the named staging directory. Omit the option for the regular build.

## Acceptance results

The isolated R4 build passed 229 focused tests across 14 suites in 25.897 seconds. The interrupted-write helper runs as a child of the recovery test. Existing-profile coverage used copies of four manual slots and the autosave. Each slot loaded and matched its archived bytes. The custom preset retained 10× FP and 0% ABS growth after switching away and back. Separate tests covered NG+ independence, manual and autosave separation, unknown JSON fields, input bindings and recovery from a torn write.

Four offscreen runs exercised graphics, audio, gameplay, language persistence, ZIP creation and all four Custom rules. Scripted controller and mouse edits produced identical audio settings. The campaign replay passed dungeon A → Home → town B → Home → A, cancel and retry, close during return and scripted exit. See `R4-stage/r4-final.log` and `R4-stage/home.log` in the local build folder.

Physical controller reconnect, audible output and visual language selection after a real restart remain manual release checks. The regular client and WPF launcher remain available while native Home is opt-in.
