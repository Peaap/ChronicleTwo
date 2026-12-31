# GeoraMod content and migration

## Managing installed content

Choose **Home → GeoraMod**. The client loads content only from `GeoraMod` beside the converted game data. A regular playtest installation uses `%LOCALAPPDATA%\chronicletwo\GeoraMod`. The former `datapacks` folder is ignored at startup.

**Upgrading an existing installation** — Before creating the new folder, select **Import legacy → Copy to GeoraMod**. This option appears when the old directory exists, the new one is absent and safe mode is off. Allow space for a second copy. Import copies folders and ZIPs, retains order and unknown configuration fields, and leaves the originals untouched. It refuses links and an existing destination. Restart after import. If you already have a GeoraMod directory, copy any missing content into it manually and review its priority in Home. Import grants no DLL permissions.

For a fresh install, place a folder or a Store or Zstandard ZIP under `GeoraMod`. Files belong at the root of the pack. Deflate archives need repacking. The game never extracts a pack into the profile.

1. Open **Mods**. The first enabled pack has highest priority. Toggle a row with Square or click the switch. Drag the handle to reorder. Left and right move an enabled row directly. New selections start at the lowest priority. To satisfy an API 1 dependency, put the required provider below the dependent pack so it loads first.
2. Return to **Validate and review**. Scanning runs on a worker using separate mounts, leaving gameplay and the active content registries alone. Cancel to abandon the scan. **Issues** lists errors and warnings. **File conflicts** shows the path, preferred source and displaced source. Select a row for longer details.
3. Choose **Save for next launch** and restart. This writes only the shared `GeoraMod/mods.json` through the atomic file writer. Backing out with changes prompts before discarding them. A detected change to pack timestamps or the saved order requires another review or reopening the manager.
4. After playing, open **Textures → Uploaded textures**. This lists the source pack and path confirmed by the renderer in this process, including fallback after a failed decode. It uses the same upload notifications as `saves/texture-uploads.jsonl`. A priority preview alone cannot establish that a particular texture appeared on screen.

**Recovery.** Use **Disable packs**, validate the empty order, save and restart. The pack files remain installed. For an emergency launch set `DC2_DISABLE_MODS=1` in the game process environment. This bypasses content and native plugins for that launch. Remove the variable on the next normal launch. If the configuration itself is malformed, startup uses base data and Home leaves the file intact for repair.

## Reviewing changes

Open **Validate and review** after editing the order. A scan uses the draft order. It does not publish changes to the current game.

- **Dependencies** lists requirements, unresolved versions and ordering errors. Open a row for details. Native requirements use the order of approved plugins in the profile.
- **Asset previews** shows PNGs alongside the original where available. Other files show their path, source and size. Small glTF files also show mesh, node and animation counts.
- **Item changes** compares the winning common, weapon, attachment, consumable, guard, Ridepod and fish tables against the base files. It shows changed values before gameplay balance modifiers. A local test override is enough to check an item without loading a save.

## Resolver and validation

- [Pack manager](../../game/src/platform/pack_manager.cpp) discovers installed and missing entries, preserves existing explicit ZIP names and unrelated JSON settings, and reverses the displayed order for the schema 1 last-wins array. A ZIP with the same stem as a folder takes precedence. Paths inside each mod stay the same.
- [GeoraMod resolver](../../game/src/platform/datapacks.cpp) prepares packs in load order for both startup and draft validation. Only startup publishes mounts, the asset catalog, enemy definitions and event modules. Each pack has to pass all three manifest checks before contributing records. Startup skips a broken pack and checks later dependencies against the accepted set.
- The scan checks case-insensitive file overlaps, including legacy gameplay aliases. Manifests have their own ID and dependency checks. PNGs go through the game decoder. Absent base images and unusual scaling produce warnings because new models can supply original textures. Other entries up to 256 MiB get a bounded read and JSON or glTF syntax checks when applicable. Larger non-image assets get a warning. Model semantics, video playback and every scene-specific override still require runtime verification.
- [Native menu](../../game/src/mod_menu.cpp) holds an unsaved draft. [API 1 modules](native-modules.md) and [gameplay definitions](gameplay-definitions.md) keep their existing formats. The [native plugin guide](native-plugins.md) explains DLL approvals and settings.

## Reproduce

Build with the normal WSL2 lock and a separate stage. Set `DC2_R5_PACK_COPY` to a private test directory containing the converted data.zip and a copy of the installed GeoraMod directory. The optional test reads both configured and all installed packs without writing the order.

~~~powershell
python.exe tools/pc-build/build_ct_wsl.py --stage-name R5-stage --jobs 8 --target darkchronicle --target darkchronicle_tests
$stage = (Resolve-Path ../windows-native-build/R5-stage).Path
$env:DC2_GAME_SRC = (Resolve-Path game/src).Path
$env:SDL_AUDIO_DRIVER = 'dummy'
Push-Location $stage
try {
    ./darkchronicle_tests.exe --gtest_filter="DatapacksTest.*:DatapacksPng.*:DataArchive.*:NativeAssetsTest.*:DataRead.*:NativeConfigReader.*:DesktopUi.*:JobPool.*:MenuMouseInput.*:SessionControl.*:AssetDirectory.*:ModelCatalogLifetime.*:NativeModel.*:NativeModelBounds.*:AudioAssetsTest.*"
} finally { Pop-Location }
python.exe -B tools/pc-build/test_mod_home.py --build $stage --data $env:DC2_DATA_ZIP
python.exe -B tools/pc-build/test_profile_home.py --build $stage --data $env:DC2_DATA_ZIP
python.exe -B tools/pc-build/test_cold_campaigns.py --home --build $stage --data $env:DC2_DATA_ZIP
~~~

Set `DC2_DATA` to the converted data directory and `DC2_DATA_ZIP` to the archive beside data.json on the same volume as the stage. The mod replay creates a hard link to the read-only base archive, copies its version metadata, and builds its own small test packs under a fresh directory. All screenshots, fixture data and logs stay outside the repository.
