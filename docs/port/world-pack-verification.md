# R20–R26 world package verification

These development checks use an isolated Windows x64 build, a provisioned copy of the converted data and disposable profiles. No example is enabled in the regular client. Keep the generated evidence directory private. It contains copies of saves and character assets.

## Interfaces and boundaries

- R20 registers package-scoped actors, placements, chapter and hourly schedules, branching dialogue, event-driven objectives, one-time rewards, campaign state and animation cues through [world definitions](../../game/src/platform/world_packs.cpp). Station Porters supplies the interaction entirely in JSON. Rosé continues to use the existing expedition provider.
- R21 packages an already rigged Chronicle glTF with its binary data, PNGs and character metadata. The SDK checks the skeleton and animation data. A disposable copy of the expedition rig exposed 13 named clips and advanced through `nod`. No retail meshes are shipped with the SDK.
- R22 edits the [random generator](../../game/src/object/dun/automap.cpp) through bounded floor recipes. After layout, [route verification](../../game/src/object/dun/floor_snapshot.cpp) traverses both sides of each tile boundary using model templates. An eligible floor gets up to eight custom attempts. The original generator remains the fallback. This check covers tile connectivity. Physical door interactions and quest keys require separate checks.
- R23 registers named layouts for quest dialogue. [Visitor controls](../../game/src/platform/world_visitors.cpp) share the same Yoga rectangles as the renderer. The public surface supports aligned panels and one or two columns of choices. It does not expose a general widget tree.
- R24 and R25 use the existing [world pass](../../game/src/platform/world_environment.cpp) and Kazarov primitives. Projected ambient particles derive their position from simulation ticks. Lighting multiplies the existing day and night channels and restores the previous light and fog state after drawing. Existing combat effects and shaders are unchanged.
- R26 uses the SDK's offline catalog CLI. It normalizes package archives, indexes versions, verifies hashes, resolves minimum dependencies and installs into the existing GeoraMod load order. The client discovers those packages at startup. No remote service or plugin trust bypass is involved.

## Reproducing the run

1. Stage the game and test binaries together with the WSL2 build helper in a separate development stage. Use fresh temporary app-data and save directories. Provide `DC2_GAME_SRC` pointing at the checkout's game/src, `DC2_TEST_ASSET_ROOT` pointing at a converted data.zip, and `DC2_TEST_VISITORS` pointing at the SDK examples/porters directory.
2. Set `DC2_TEST_SAVE_COPIES` to a directory with a copied town autosave and `DC2_TEST_PARTY_SCENES` to a new directory path. Run `darkchronicle_tests.exe --gtest_filter=NativeGame.GeoraModVisitorCampaign:NativeGame.PartyPassengerReplayFixtures`. Check both pass without skips. The latter exports 18.json and 120.json for the passenger cars.
3. Run [test_world_packs.py](../../tools/pc-build/test_world_packs.py) with `--build` pointing at the stage, `--sdk` at GeoraMod, `--data` at an isolated data.zip with adjacent data.json on the same drive, `--trains` at the exported fixtures and `--actor` at a provisioned Expeditions.zip. The script creates a unique test directory and unlinks its temporary data archive link on exit.
4. In the SDK, run `python -B -m unittest discover -s tests`. In the client, run `python -B tools/pc-build/check_georamod_sdk.py --sdk ../GeoraMod`. Use the existing campaign, state, Wasm and registered-item scripts for plugin fixtures.

## Results

The offline catalog installed Station Porters. Mouse, keyboard, D-pad and left-stick replays selected the second choice. Confirming the first accepted the contract. The native campaign test disabled and re-enabled the package mid-quest, retried a full bag, reloaded after collection, refused duplicate payment and preserved a future record. Both train fixtures loaded the expedition Wasm policy alongside Station Porters. Walking up to Rosé and confirming opened her conversation on both trains. The copied profile had two active expeditions and both greetings reported two. Neither fixture autosave changed.

Dungeon Lab used seeds 1234, 4321 and 9768 on internal stage/floor pairs 0/3, 1/1 and 4/1. All nine produced five rooms and a reachable exit with no fallback. Lab remaps the first requested floor in stage 0. Fixed layouts are excluded.

The 960×540 offscreen replay used the same 860-frame Palm Brinks path and seed for each variant. The last 240 measured busy ticks produced these timings.

| Scene | Median ms | 95th percentile ms |
| --- | ---: | ---: |
| Default | 3.62 | 4.70 |
| 32 motes | 3.56 | 4.21 |
| Motes, lighting and fog | 3.47 | 3.76 |

Every 60-tick sample from 60 to 780 reported 32 visible particles. The baseline, effect and lighting captures were different. Removing the scene rules restored the baseline image byte for byte. These are single-run host timings under concurrent work. They do not establish a speedup or measure GPU time independently.

The native regression sweep passed 669 tests with six fixture-dependent skips. The town layout autosave case failed once in an earlier sweep. It then passed three isolated runs and both subsequent sweeps. The initial cause is unconfirmed. The SDK passed 17 tests and validated all 17 bundled packages separately. Inputs were scripted. No physical controller was tested.
