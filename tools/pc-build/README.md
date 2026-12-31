# Windows build and playtest guide

For Dungeon Lab, replay controls, mounted files, event tracing and timing reports, see the [Developer Mode guide](../../docs/port/developer-mode.md).

## GeoraMod Wasm

Windows builds include [WebAssembly support](../../docs/port/wasm-evaluation.md). Each plugin needs explicit approval. For older offline dependency bundles, provision `sources/ct_wamr` from the SHA-256-pinned [source archive](../../game/wasm/CMakeLists.txt) in both the Windows and WSL2 dependency roots. Use `--no-wamr` with `build_ct_wsl.py` or `-DCT_GEORAMOD_WASM=OFF` with CMake for an interpreter-free build. Use `DC2_DISABLE_WASM=1` to bypass only Wasm for a session.

## Optional Discord Rich Presence

Before building, provision Discord Social SDK 1.11.25943 from your Discord developer download.

```powershell
python tools/pc-build/install_discord_sdk.py "$HOME\Downloads\DiscordSocialSdk-1.11.25943.zip"
```

The installer verifies the x64 release DLL, C header and notices against pinned SHA-256 hashes in the script. Keep the archive and ignored `game/local-discord` directory out of Git. Both build paths stage `discord_partner_sdk.dll` and `Discord-LICENSE.txt` alongside the game. Without the SDK the build omits presence. At runtime the game loads the DLL only when enabled under Home → Profile → Discord Rich Presence. A missing DLL disables presence for that session. The desktop client handles RPC without account linking.

## Checkout

Run these commands in PowerShell from the ChronicleTwo checkout. Both private repositories require access. A recursive checkout uses the exact Kazarov revision recorded in the parent commit.

```powershell
git clone --branch windows-native --recurse-submodules https://github.com/Peaap/ChronicleTwo.git ChronicleTwo-source
Set-Location ChronicleTwo-source
# After pulling a new parent commit
git submodule update --init --recursive
```

## Native Home and the Windows starter

Double-click `../DarkChronicle.Launcher.exe` or run `run.bat`. The filename keeps existing shortcuts working. A self-contained helper stages the game under the build lock. The game owns the SDL window, title, options, profile and campaign. No WPF or separately installed .NET Desktop Runtime is required to play. Pass arguments such as `run.bat -ShowFps` for the direct development launch.

Build with `build.bat` and the .NET 10 SDK. Use `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/windows/start-launcher.ps1 -BuildOnly` to rebuild only the helper. After changing [release notes](../windows/Updater/releases.json), rebuild the game too. The client embeds the notes at build time.

Development uses `../windows-native-profile`. Continue reads existing saves, Profile manages backups and optional title music, and [GeoraMod](../../docs/port/unified-native-r5.md) manages content, load order, validation and [plugin settings](../../docs/port/native-plugins.md). The [packaged client](../windows/PLAYTEST-RELEASES.md) uses its existing playtest profile and signed release manifest for updates and recovery. The development directory stays outside that update channel.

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

Native Home can import the player's PAL data. By default the client looks for it at `%LOCALAPPDATA%\chronicletwo\data.zip` (or a loose `data` directory). For automated tests use an isolated run directory as described in [headless replays](../../docs/port/headless-replays.md). Keep saves, extracted archives, model exports, SDK binaries, profiles and captures local.

## Native Windows presets

With the sibling Windows dependency bundle installed, use CMake 4.4.5 from that bundle. Configure with `cmake --preset windows-tests` and build with `cmake --build --preset windows-tests`. The other presets are `windows-release` and `windows-debug`. Each has its own output under `../ct-presets/`. Run the resulting executable there. The launcher scripts use their own build directories.

## Local validation

From PowerShell at the checkout root, use the same provisioned WSL2 setup as the game build. Install CMake and CTest 3.29 or newer on Windows for test selection. Keep the regular live build terminal open if you want to watch Ninja.

```powershell
.\validate.bat                         # current edits, or the latest commit on a clean tree
.\validate.bat --base private/windows-native
.\validate.bat --plan                  # preview using the last validation build
.\validate.bat --full --jobs 8 --parallel 4
.\validate.bat --install-hook          # once per checkout, optional
```

The local pre-push hook checks pushes to `private` targeting `windows-native`. It compares the exact outgoing commit with the previous remote tip and requires the outgoing HEAD and a clean checkout. It leaves other refs alone. The installer refuses to overwrite an existing hook or configured hooks directory. To uninstall, remove only the hook marked **ChronicleTwo local WSL validation** from the path printed at installation.

The [selector](validate.py) considers staged, unstaged and untracked files, deletions, renames and the pinned Kazarov checkout. Markdown documentation under docs, the root README and changelog, and Markdown issue templates skip the native build when changed alone. For an implementation change it combines related feature tests with Ninja's recorded test consumers of the matching header. A test-only edit runs that translation unit. Save, engine, shared infrastructure and unfamiliar changes fall back to all local non-GPU CTest cases. An edit which selects only GPU cases also falls back. Use a separate interactive GPU check for renderer changes.

The build shares the WSL mirror, caches and build lock. Windows runs CTest in `../windows-native-build/validation-stage` with isolated settings and saves. Reports include `reports/selected.txt`, `reports/ctest.log` and `reports/tests.xml`. An empty run, failed build or failing test returns nonzero. The plan is advisory until you build. `--full` also cross-compiles and runs the Rust publisher tests, as do Kazarov and game data changes. Tests needing retail imports or user save copies can skip. Run `python -B tools/pc-build/test_validate.py` for selector checks.

The private Windows workflow runs on demand and for releases. See the [release gate](../windows/PLAYTEST-RELEASES.md#release-verification).

## Changes in this branch

* The raster build uses JSON layouts for game menus, matching pointer positions, independent HUD scaling and widescreen anchors. See [menu layout examples](../../docs/PC.md). The original menu backdrop and autosave notification PNGs ship with the source.
* Movement uses floating-point camera-relative input on the raster path. Regression fixtures cover movement, collision, inventory and Ridepod equipment.
* The raster renderer recycles uploads and render targets after completion. Read [resource lifetimes](../../docs/port/raster-resource-lifetimes.md) before changing allocation or synchronization.
* The [weapon prototype](../../docs/weapons/README.md) generates its model locally. Its exported catalog and clip tables are ignored by Git.

## Existing installations

Close the game and build tools before renaming sibling directories. Rename `ct-wsl-build` to `windows-native-build` and `pre-ray-tracing-profile` to `windows-native-profile` in place. Keep any save and photo junctions intact. If both old and new directories already exist, back them up and compare the contents before choosing a profile. The WSL2 source mirror and compiler caches stay in `~/ct-pre`.

For the optional Windows-hosted build, rename `ct-raster-build` to `windows-native-local-build` and run `build.bat -WindowsBuild -Fresh` to regenerate absolute CMake paths.
