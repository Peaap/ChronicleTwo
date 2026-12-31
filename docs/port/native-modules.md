# Windows datapack modules, API 1

Use a separate test data directory and save profile. A module is a folder
or ZIP in the existing datapacks directory beside the game data. Plain
asset packs still work. Only registered native capabilities can run.
This API does not load DLLs or execute pack scripts.

From the source root, create a module and validate packs in load order.

~~~powershell
python tools/chronicle_mod.py new floors example.floors floor_clear
python tools/chronicle_mod.py new hunts example.hunts monster_defeated
python tools/chronicle_mod.py check floors hunts
~~~

Place both folders under `datapacks`. Merge their names into the existing
`datapacks/datapacks.json`, preserving other packs.

~~~json
{"schema_version":1,"load_order":["floors","hunts"]}
~~~

A ZIP must have `chronicle.mod.json` at its root. Choose Store for maximum
compatibility. Kazarov accepts Store and Zstandard (93). Python needs
Zstandard ZIP support to read compressed manifests. Deflate is unsupported.
The checker validates the manifest and dependency order. The runtime
also checks the archive and asset paths. A rejected pack is skipped along
with dependents whose requirements are no longer met. An invalid order
document disables the pack set for that launch. See the [native pack
manager](unified-native-r5.md) for priority, validation and safe mode.

Example `hunts/chronicle.mod.json` with an optional dependency declaration
that makes the floors module mandatory for this configuration.

~~~json
{
  "api": 1,
  "id": "example.hunts",
  "version": 1,
  "requires": {"example.floors": 1},
  "capability": "event_counter",
  "event": "monster_defeated",
  "counter": "total"
}
~~~

- The manifest limit is 65536 bytes. IDs and counter names use 1 to 64
  lowercase ASCII letters, digits, dots, underscores or hyphens.
- Version integers range from 1 to 2147483647. Each required ID must
  already be loaded at its minimum version or higher. Duplicate IDs,
  cycles and missing requirements fail validation.
- Select one event per module from `floor_clear`, `monster_defeated`,
  `weapon_level`, `expedition_collected` and `spheda_win`. Only credited
  kills count. Counters saturate at the maximum unsigned 64-bit value.
- Read a counter on the game thread using `dc2::mods::Counter(id)`.
  The game saves it under `pc.progression.data.mods[id].data[counter]`.
  Keep IDs and counter names stable. Missing modules retain their data.
  A version mismatch preserves the old record and disables writes to it.
  There is no automatic data migration or gameplay mutation capability.

To verify persistence, clear a floor with both modules, save to a test
slot, disable hunts, load and save again, then restore hunts. Its count
should resume from the first save. The native regression test is
`DatapacksTest.NativeModulesKeepIndependentCountersAndMissingSaveData`.
