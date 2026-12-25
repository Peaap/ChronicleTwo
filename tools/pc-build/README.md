# Windows build and playtest guide

Run these commands in PowerShell from the ChronicleTwo checkout. Both private repositories require access. A recursive checkout uses the exact Kazarov revision recorded in the parent commit.

```powershell
git clone --branch windows-native --recurse-submodules https://github.com/Peaap/ChronicleTwo.git ChronicleTwo-source
Set-Location ChronicleTwo-source
# After pulling a new parent commit
git submodule update --init --recursive
```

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
