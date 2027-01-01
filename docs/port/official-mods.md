# Gameplay packages

Open **Home → GeoraMod → Mods**. Select a package, adjust the panel on the right, then choose **Save config**. The Balance button in the Mods footer selects the default packages. See [R15 controls](georamod-loader.md).

## Optional quality-of-life modules

Search for **QoL** in Home → GeoraMod → Mods. Each of these twelve packages starts disabled. Use Square or the list switch to enable a package for your current preset. Adjust its settings on the right and choose **Save config**. The packages use built-in engine rules and require no DLL or Wasm approvals. Safe mode suppresses them.

| Package | How to use it |
| --- | --- |
| Weapon planner | In Item, open Build Up and press Square to plan a route. Choose a goal, open Compare, then pin a route. In town and dungeons, the HUD shows the next target and counts missing stats and enemies for equipped weapons on that route. The existing planner works without this HUD. |
| Automatic repair | In dungeon field control, use one matching powder from the main bag when an equipped human weapon drops to 15% WHP or less. Set the threshold from 5% to 50%. Item bans take precedence. |
| Dungeon checklist | During exploration the HUD counts remaining foes and unopened chests and reports whether the normal floor key is held. Special exits can have other requirements. |
| Responsive Wrenches | Adjust Sigma Breaker and Grade Zero combo playback from 100% to 150% in 5% steps. Enabling starts at 125%. Charged strikes, running, guns and other weapons keep their original speed. Damage and wear per hit stay the same. |
| Chest Scene Skipper | Ordinary dungeon chests grant the item and show its name in the field. Clown choices, mimics, special traps and back rooms retain their normal sequences. |
| Inventory organizer | In the bag press L3 to type an ASCII name filter. Enter applies it, Delete clears it, Back cancels. R3 favorites an item type and moves it to the top. Press R2 and R3 together to lock or unlock all copies of that type. The lock blocks shop sales, discard and Spectrumize. It does not reserve consumables for crafting, automatic repair or story events. Marks live in `qol-items.txt` in the profile save folder. |
| Loot magnet | Extends loose pickup range to at least 5 m by default, adjustable from 2 to 12 m. It still waits for the pickup delay and normal collection checks. |
| Crafting shopping list | At the Make quantity prompt press R3 to track that recipe and quantity. Press it again on the same selection to unpin. The town and dungeon HUD updates ingredient shortfalls. One list is kept for this session. |
| Photo checklist | In Make or the Idea Book press R3. Left and Right page through missing subjects. An exclamation mark flags selected time-sensitive subjects. These are reminders, not automatic story stops or an exhaustive missability check. Back or R3 closes the panel. |
| Autosave history | With normal autosaves enabled, retains the previous verified autosave in one of 2–10 rotating files (default 5). Look in `save-recovery/autosave-history` beside the normal slot directory. To recover, close the client, copy the current autosave somewhere safe, then copy the desired history file to the normal autosave path as `autosave.json`. Use modification times to choose a generation. Lowering the count leaves higher-numbered files untouched. |
| Georama history | While placing parts, the existing Undo button now steps through up to 32 placements. R3 redoes the last undone placement if placement checks and stock allow. New placements clear redo. Leaving placement mode clears the history. Painting, moving and demolition are outside this history. |
| Faster animations | Accelerates menu frame transitions and fades by 2×, 3× or 4×. Combat, cutscenes and simulation ticks keep their normal speeds. |

L3 and R3 mean stick clicks. The default keyboard equivalents are V and B. Middle mouse also maps to R3. Use the current bindings if you remapped them.

### Playtest coverage

Run `tools/pc-build/test_playtest_scenes.py` with the usual executable, data and output arguments for the default suite. Add `--essentials` for all twelve modules plus organizer, checklist, placement, route and recipe captures. The runner creates temporary profiles and checks the activated module count in each log. Set `DC2_PLAYTEST_USE_BALANCE=1` only when explicitly testing a run directory with its own `balance.json`. This copies that file into the isolated AI worker before startup. It does not import saved games or plugin approvals.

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
