# Phase 21 — Windows asset database

Use Python 3.10+ with SQLite. Start with a **converted** character directory. The pipeline packages native glTF 2.0 and gameplay metadata. Authoring, rigging and raw GLB conversion remain upstream.

Save this as `project.json` beside the `chara`, `textures` and `gameplay` directories.

```json
{
  "schema_version": 1,
  "assets": [
    {"id": "npc.expedition.coordinator", "kind": "npc", "path": "chara/expedition.gltf"}
  ]
}
```

Run `python -B tools/asset_database.py work/project.json staging/Coordinator.zip`. Use a dedicated output path. Copy only the ZIP to the converted data's sibling `datapacks` folder and add `Coordinator` to its existing `datapacks.json` load order. Restart to remount. Keep content, ZIPs and local caches outside source control.

## Identity and dependencies

* Keep the same declared ID when moving a file. IDs start with a lowercase ASCII letter and allow lowercase letters, digits, dots, underscores and hyphens up to 128 characters. Paths are relative to the project directory and double as virtual paths.
* Each row accepts a `dependencies` array of IDs in the same project. Use `data` and `texture` for opaque files, `model` for glTF with local dependencies, and `npc` for a character with the info profile. Declare shared files explicitly for stable independent IDs. Generated children inherit their owner's ID and role or array index and are internal to the pack.
* The compiler follows local buffer and image URIs, including parent paths inside the project. NPCs also require a matching `.game.json` and `gameplay/<stem>.character.json`. PNG paths in the game metadata are project-relative. Encoded, remote and inline URIs are unsupported.
* The archive contains `chronicle.assets.json` in dependency order. Mounting rejects unresolved rows, duplicate IDs, absent files and invalid NPC metadata links as one pack. The first accepted pack owns an ID. Existing path override priority still applies when different packs supply the same path. Use unique paths to isolate content.
* The coordinator resolves by ID first and retains the legacy expedition and base character fallbacks. The runtime checks the declared graph at mount. The model loader still validates actual model contents at load time. Legacy packs require no manifest.

## Incremental publishing and recovery

The adjacent `.assets.sqlite3` is disposable. The assets table stores IDs, paths, kinds, transitive SHA-256 fingerprints and payloads. The edges table records dependencies. The compiler rereads inputs to detect edits even when timestamps match. Changed dependencies invalidate all dependents. A clean run leaves the ZIP untouched. A changed run writes a whole new deterministic ZIP from the cache and replaces the destination atomically. Missing inputs and interrupted publication retain the previous pack. A missing or changed ZIP is regenerated on the next build. Use a separate output per project and avoid editing inputs during compilation.

## Verification

Run `python -B tools/test_asset_database.py` and the `DatapacksTest.*` native suite. For the optional real character test set `DC2_TEST_ASSET_ROOT` to an empty disposable data directory with a sibling datapacks directory containing the compiled coordinator and load order. Run the test binary with `--gtest_filter=AssetPipeline.LoadCompiledCoordinator`. It requires a loaded frame and nonempty motion actions.

The isolated Rosé import contained 13 entries. The second pass reused all 13. Editing her game metadata rebuilt two entries and reused 11. Removing one texture prevented publication and left the ZIP byte-identical. Native asset, NPC, campaign and save suites passed. Seven offscreen replay cases matched the Phase 23 reference including image hashes.
