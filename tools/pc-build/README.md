# Windows build and playtest guide

## Optional Discord Rich Presence

Before building, provision Discord Social SDK 1.11.25943 from your Discord developer download.

```powershell
python tools/pc-build/install_discord_sdk.py "$HOME\Downloads\DiscordSocialSdk-1.11.25943.zip"
```

The installer verifies the x64 release DLL, C header and notices against pinned SHA-256 hashes in the script. Keep the archive and ignored `game/local-discord` directory out of Git. Both build paths stage `discord_partner_sdk.dll` and `Discord-LICENSE.txt` alongside the game. Without the SDK the build omits presence. At runtime the game loads the DLL only when enabled in the launcher. A missing DLL disables presence for that session. The desktop client handles RPC without account linking.

## Checkout

Run these commands in PowerShell from the ChronicleTwo checkout. Both private repositories require access. A recursive checkout uses the exact Kazarov revision recorded in the parent commit.

```powershell
git clone --branch windows-native --recurse-submodules https://github.com/Peaap/ChronicleTwo.git ChronicleTwo-source
Set-Location ChronicleTwo-source
# After pulling a new parent commit
git submodule update --init --recursive
```

## Windows launcher

Double-click `../DarkChronicle.Launcher.exe` to play. This Windows x64 executable requires the .NET 10 Desktop Runtime. No script runs on normal startup. The optional setup and support screen still uses PowerShell. Install the .NET 10 SDK to rebuild. After compiling the game, `build.bat` publishes the launcher if its sources changed. Close the launcher before rebuilding it. Arguments such as `run.bat -ShowFps` still open the game directly.

For each release, prepend an entry to `tools/windows/Launcher/releases.json`. The first entry sets the Home heading, window title and Windows product version. Keep the first three highlights short enough for one line each. Full release notes lists every version in file order. Run `powershell.exe -ExecutionPolicy Bypass -File tools/windows/start-launcher.ps1 -BuildOnly` to publish without rebuilding the game.

Place your own optional `key-art.jpg` and `logo.png` in `../Development/dark-chronicle-launcher/assets`. The build copies them into `../windows-native-build/Launcher/assets`. The source includes Averia Sans Libre and Averia Serif Libre with their OFL licenses.

Graphics and controls edit `../windows-native-profile/config.json` immediately. Choose a keyboard action and press its replacement key, or click the listening button for a mouse binding. Delete resets that action. Mods lists global datapacks under `%LOCALAPPDATA%/chronicletwo/datapacks` with the highest priority first. Close the game before editing.

Mods scans installed folders and ZIPs when opened, refreshed or reordered. Validation compares PNG paths and dimensions with the base data and decodes matching PNGs. Issues flags unreadable packs, invalid files, unmatched paths, scale warnings and active conflicts. This scan covers PNG replacements. Mip chains, model overlays and final selection depend on the game. Loaded reads `windows-native-profile/saves/texture-uploads.jsonl`, reset at game startup. Each unique pack and path is logged once after renderer texture creation, including cache hits. An upload can occur before the object appears on screen. Disable automatic launcher closing for live monitoring.

Saves defaults to the latest slot by modification time, including autosaves. Select a specific slot to pin it or choose Title screen. The launcher remembers this choice, English by default for language, and the close preference in `windows-native-profile/launcher.json`. Play hands the filename to the game's save validator. A failed load leaves you at the title. Backups go to `windows-native-profile/backups`. Home also links to the disc import and support screens.

For a local check with artwork and an existing profile, run `powershell.exe -ExecutionPolicy Bypass -File tools/windows/start-launcher.ps1 -Check`. It uses copied saves and configuration and test packs under `../windows-native-build/launcher-check/ui` and outputs ten page captures there.

### Gameplay balance

The game reads `windows-native-profile/balance.json` once at startup. A missing file selects Enhanced. Use Gameplay to select a preset or make a Custom copy. Switching to another preset keeps your custom values. Changes take effect on the next game launch, including when starting the game directly with the same run directory.

| Preset | Fishing points | Lure | ABS growth | Carry excess |
| --- | ---: | ---: | ---: | --- |
| Enhanced | 115% | 2× | 25% | Yes |
| Original | 100% | 2× | 50% | No |
| Hardcore | 85% | 2× | 75% | No |

Example profile for manual editing

```json
{
  "preset": "Custom",
  "custom": {
    "fp_percent": 150,
    "lure_multiplier": 2,
    "abs_growth_percent": 35,
    "abs_overflow": true
  }
}
```

[The shared catalog](../../game/src/platform/balance-presets.json) defines the preset names, defaults and valid numeric choices for both builds. Invalid custom fields fall back to the corresponding Enhanced values. The first two weapon levels cost the base amount. Each subsequent level adds the chosen percentage of that base. Existing weapons on a recognized curve retain their progress fraction when loaded. Ordinary catches apply the FP percentage before the lure multiplier. These presets leave all other settings alone.

## Workstation prerequisites

These scripts drive an already provisioned toolchain. They do not install SDKs or extract a disc. For dependency recipes see [the CI image](../ci/Dockerfile) and [the CMake preload](../ci/dependencies.cmake). Keep one workspace per checkout because sibling build directories, profiles and the Linux mirror are shared by name.

* Install Git, Python 3.11 or newer, Windows tar and WSL2 with the distribution named `Ubuntu-24.04`. Windows Terminal displays the live log when available.
* On Windows, place `ct-build-deps` and `streamline-sdk-v2.14.16` next to the checkout. The WSL configure step reads `ct-build-deps/rust/1.99.0-gnullvm/bin/libunwind.dll`. The [Windows configuration script](configure_ct_build.ps1) lists the layout for the Windows-only builds.
* In Linux, provision CMake, Ninja, ccache, Rust with the Windows gnullvm target and CXX bridge. Under `~/ct-pre` provide `llvm/bin` with LLVM-MinGW, `sccache`, `glsl/bin/glslang`, `streamline-sdk-v2.14.16` and `ct-build-deps` with the Windows target dependencies. [ct-wsl.sh](ct-wsl.sh) lists the exact paths, including SDL 3.4.22 and Vulkan 1.4.370. Include Yoga 3.2.1 in the dependency bundle under sources/yoga.
* Reserve `~/ct-pre/src` for the disposable mirror. The sync copies tracked and nonignored working files in both repositories and removes previously mirrored paths deleted on Windows. Edit the Windows checkout. Keep private data outside both source trees.

## Build and run

```powershell
# Windows-native on WSL2, game only
.\tools\pc-build\build_windows_native.ps1
# Include tests and select a worker count
.\tools\pc-build\build_windows_native.ps1 -Tests -Jobs 12
..\windows-native-build\darkchronicle_tests.exe '--gtest_filter=GameMenuLayout.*'
# Interactive playtest
.\tools\pc-build\launch_windows_native.ps1 -ShowFps
```

Use `-Fresh` to regenerate CMake configuration. The WSL build keeps compiler, Cargo and ThinLTO caches in `~/ct-pre/cache`, appends to `~/ct-pre/build.log` and stages changed outputs in `../windows-native-build`. Close the running playtest before launching an updated executable. The launcher copies the completed build under the playtest name while holding the build lock.

| Build | Commands under `tools/pc-build` | Output | Run directory |
| --- | --- | --- | --- |
| Windows-native, WSL2 | Commands above | `../windows-native-build` | `../windows-native-profile` |
| Windows-native, local toolchain | Add `-WindowsBuild` to both Windows-native scripts | `../windows-native-local-build` | `../windows-native-profile` |

The interactive launcher expects the player's extracted PAL data at `%LOCALAPPDATA%\chronicletwo\data.zip` (or a loose `data` directory). For automated tests use an isolated run directory as described in [headless replays](../../docs/port/headless-replays.md). Keep saves, extracted archives, model exports, SDK binaries, profiles and captures local.

## Native Windows presets

With the sibling Windows dependency bundle installed, use CMake 4.4.5 from that bundle. Configure with `cmake --preset windows-tests` and build with `cmake --build --preset windows-tests`. The other presets are `windows-release` and `windows-debug`. Each has its own output under `../ct-presets/`. Run the resulting executable there. The launcher scripts use their own build directories.

## Changes in this branch

* The raster build uses JSON layouts for game menus, matching pointer positions, independent HUD scaling and widescreen anchors. See [menu layout examples](../../docs/PC.md). The original menu backdrop and autosave notification PNGs ship with the source.
* Movement uses floating-point camera-relative input on the raster path. Regression fixtures cover movement, collision, inventory and Ridepod equipment.
* The raster renderer recycles uploads and render targets after completion. Read [resource lifetimes](../../docs/port/raster-resource-lifetimes.md) before changing allocation or synchronization.
* The [weapon prototype](../../docs/weapons/README.md) generates its model locally. Its exported catalog and clip tables are ignored by Git.

## Existing installations

Close the game and build tools before renaming sibling directories. Rename `ct-wsl-build` to `windows-native-build` and `pre-ray-tracing-profile` to `windows-native-profile` in place. Keep any save and photo junctions intact. If both old and new directories already exist, back them up and compare the contents before choosing a profile. The WSL2 source mirror and compiler caches stay in `~/ct-pre`.

For the optional Windows-hosted build, rename `ct-raster-build` to `windows-native-local-build` and run `build.bat -WindowsBuild -Fresh` to regenerate absolute CMake paths.
