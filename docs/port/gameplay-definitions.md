# Gameplay datapacks for Windows

## Modding decision

Use versioned JSON for content and compiled C++ for behavior. Share small packs with stable IDs. A player can change a stat, combine packs or remove one without building the client. The game keeps responsibility for simulation, AI, saves and scene lifetime. No new script runtime, executable downloads or DLL loader are required.

* The [asset catalog](asset-database.md) identifies files and their dependencies.
* `chronicle.gameplay.json` defines content and selects where to use it. This file works alone. It can also sit beside an asset catalog or an API 1 [module manifest](native-modules.md) in the same pack. The module checker only checks the module manifest.
* New mechanics should expose narrow, versioned native capabilities. Future trusted extensions need a separate lifecycle and compatibility contract in Phase 24. Keep ordinary packs data-only.

## Try a variant

Use a build containing Phases 21, 22 and 19. Copy [dockyard](examples/dockyard/chronicle.gameplay.json) as a directory under the `datapacks` folder beside the converted data, or put `chronicle.gameplay.json` at the root of a **Store** ZIP called `dockyard.zip`. Add `dockyard` to the existing load order in `datapacks/datapacks.json`. An empty test setup looks like this.

~~~json
{"schema_version":1,"load_order":["dockyard"]}
~~~

Restart the game and generate dungeon 3, floor 1. The Captain inherits a guard's HP, defense and rage hit threshold. It changes attack and rewards. Change the guard's HP and restart to try again. Remove the entry from load order and restart to disable. Existing active actors don't reload in place. The sample has no retail files and is disabled by default.

## Schema 1

The root object contains integer `schema_version` 1, a nonempty `enemies` array and an optional `placements` array. Maximum file size is 1 MiB.

* Give every enemy a unique `id` such as `dockyard.captain`. Use up to 96 lowercase ASCII letters, digits, dots, underscores and hyphens. Start with a letter and include a dot. Empty namespace segments are invalid.
* Specify exactly one numeric `base` from the existing monster table or an `extends` ID. Bosses and mimics cannot be bases. Parents can appear later in the file or in an earlier accepted pack. Unspecified fields inherit. Optional `name` accepts 1–31 English letters, digits, spaces, periods, apostrophes or hyphens and must contain a non-space character.
* Put integer overrides in `stats`. The supported ranges are below. These are base values before normal game modifiers.
* A placement names a local `enemy` and uses internal `dungeon` (0–6) and `floor` (0–161) indices. The map must already spawn that base. Optional `every` (1–65535, default 1) selects successful ordinary placements of that species starting at the first. A value of 2 selects the first, third, fifth and so on. This consumes no random numbers. It does not add spawns or change scripted, bonus, boss, trial or back room placements.
* First accepted pack owns each ID and each dungeon, floor and base combination. Duplicate claims, missing parents, cycles, unknown fields or invalid values reject the offending pack before its gameplay, module and asset entries become visible. Inspect the startup log for the pack name and reason.

| Stat | Range |
| --- | --- |
| hp | 1–100000 |
| attack | 0–4095 |
| defense | 0–255 |
| abs, gilda | 0–9999 |
| rage_hits | 1–255 |
| rage_percent | 100–300, default 130 |
| rage_duration | 1–3600 in the existing rage timer units, default 900 |

## Runtime boundary

The ordinary floor generator passes a resolved definition by value into the activation path. Each monster keeps its own parameters. The shared base table, species identity, model, scripts, AI and save IDs stay intact. A variant has no separate bestiary entry or persistent identity. Removing a pack changes future spawns without remapping save IDs.

Phase 19 attaches a monster combat component to a generation-checked scene handle before initialization scripts run. It holds the variant ID, attack and rage settings. The game still owns mutable health, damage and timers. Suspended actors cannot be queried, retirement clears the component and reusing a slot starts clean. Do not retain a component pointer across spawns, script calls or scene changes.

## Verification

Run the following from source with a test executable and converted data. Choose an output directory on the same volume as the ZIP for the temporary read-only use of a hard link. The adjacent `data.json` is required. Each capture gets its own profile.

~~~powershell
python -B tools/verify_enemy_variant.py path/to/game.exe --data-zip path/to/data.zip --out path/to/test-results
~~~

The harness compares the executable hash across five launches with seed 1234. It checks regular Corsairs at 230 HP, a Captain at 300 HP alongside a regular Corsair, an inherited change to 387 HP, disabling the valid pack, and rejecting a cycle. See `DatapacksTest.Gameplay*` and `ActorRegistry.MonsterComponentsRespectCapacityReuseAndTeardown` for the native checks.
