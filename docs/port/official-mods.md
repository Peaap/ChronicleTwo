# Gameplay packages

Open **Home → GeoraMod → Mods**. Select a package, adjust the panel on the right, then choose **Save config**. The Balance button in the Mods footer selects the default packages. See [R15 controls](georamod-loader.md).

## Using the assists

- **Town sprint** adds up to 45% by default. The bonus ramps from 80% stick deflection to full input. Choose 0% for regular speed. The dungeon controller stays unchanged.
- **Auto Fishing** enables L3 (keyboard V by default) to start and stop casting, hooking, reeling, confirming catches and re-equipping matching bait. Fishing starts in manual mode.
- **Easy Fishing** assists with hooking and reeling after a manual cast. It starts off. Turn it off as well for completely manual control.
- **Fast Fishing** affects active Auto Fishing. Bait waits and lure charges default to 4×, fights and catch displays to 2×. Story fishing keeps its normal speed. FP and lure bonuses are separate.
- **Guaranteed Spheda** guides the shot. **Spheda revisit** lets you return to an unfinished hole on an eligible cleared floor.
- **Fill Idea Book** and **Complete scoops** control the confirmed action on the Memo screen. With both off the action disappears. Scoop-only works even if all ordinary ideas are known. Donny still handles the rewards.
- Turning off the **Macho Sword** or **Aga's Sword** closes incoming Build Up routes. Owned copies keep their item IDs, equipment, stats and outgoing routes. Disabled expeditions pause. Enabling them again restores access to pending rewards. New Game Plus controls the post-credits offer. Existing campaigns retain their status.

## Making a pack

Install a folder or ZIP as described in the [GeoraMod guide](unified-native-r5.md). Put this file at its root as `chronicle.gameplay.json`. A rules-only pack needs no enemies, native library or Wasm module.

```json
{
  "schema_version": 1,
  "rules": {
    "town_run_percent": 20,
    "auto_fishing": true,
    "fast_fishing": true,
    "fish_wait_rate": 3,
    "guaranteed_spheda": false
  }
}
```

Rules can coexist with enemies and placements. Validation rejects a whole pack if a field is unknown, has the wrong type, falls outside its range or is already supplied by another enabled external pack. Resolve duplicate owners before saving the order. Runtime mounts providers first, so an invalid hand-edited order preserves the first accepted provider. A failed pack never reserves a rule.

The [official manifests](../../game/official-mods) use the same rule keys. CMake bundles them with the [playsets and choices](../../game/src/platform/balance-presets.json). Bundled and external packages use the same manifest for metadata, gameplay rules, weapon balance and Build Up routes. The public GeoraMod SDK includes a checker and a matching Town Sprint example. The [field table](../../game/src/platform/gameplay_balance.cpp) defines these limits.

| Rule | Accepted values |
| --- | --- |
| town_run_percent | Integer 0–100 |
| abs_ground_seconds | Integer 1–60 |
| fish_wait_rate | Integer 1–8 |
| fish_fight_rate, fish_result_rate | Integer 1–4 |
| fp_percent, lure_multiplier, abs_growth_percent | Integers from the choices list |
| Other fields | JSON true or false |

## Profiles and compatibility

Built-in shared rules and the selected playset supply defaults. Legacy Custom and assist values apply next, then local `balance.json` → `georamod` → playset overrides, then mounted packs. An external owner locks the corresponding value. Editing Fast Fishing, Guaranteed Spheda or Custom sliders in Gameplay clears that setting's local override for the current playset. Reading a profile performs no migration writes. Campaign saves never store the resolved rules. Launch with `DC2_DISABLE_MODS=1` for base rules without changing the profile.

Run `tools/pc-build/test_official_mods.py --build BUILD --data DATA.zip --size 2560x1440` with a staged build and converted archive on the same volume. It replays Home with isolated profiles and captures the menus. The gameplay replay cases are `fishing-auto`, `fishing-fast`, `fishing-bite`, `fishing-easy` and `spheda-guided` in `tools/timing_replay.py`. For compatibility testing set `DC2_TEST_SAVE_COPIES` to a disposable copy of the slot directory and `DC2_GAME_SRC` to the absolute game/src directory.

## Expeditions and Party

[Expeditions](../../game/official-mods/expeditions) uses the [public party ABI](../../game/include/georamod_party.h). The SDK tool `tools/party_pack.py` combines that directory with a local coordinator art ZIP. Keep the art outside the source checkout. Use the tool's `--install` option on a copied GeoraMod directory with the old art pack enabled. It retains the old ZIP, saves the original order and binds the new provider by name.

The bundled definition supports older profiles until they register a provider. With a registered provider, disabling its ZIP pauses trips and hides the coordinator. Re-enabling it restores access. Changing load order never rewrites saves. Preserve job IDs and choices when updating. The host retains the menu, scene and inventory operations. Board choice, hunt outcomes, training, AP rates, greetings and appearance rules come from the party policy.

For regression tests, point `DC2_TEST_ASSET_ROOT` to the isolated archive beside GeoraMod and set `DC2_TEST_SAVE_COPIES` to the copied directory of slot JSON files. Run `NativeGame.Party*`, `AudioAssetsTest.SystemMenu*` and `tools/pc-build/test_party_loop.ps1` on the staged build. Check the log for `Wasm, pack` when testing the combined ZIP.
