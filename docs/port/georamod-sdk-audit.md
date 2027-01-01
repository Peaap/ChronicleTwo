# R17 · GeoraMod SDK audit

The R17.1 audit identified a gap when loading a campaign. Pickup events alone could not tell a mod what was already in the bag. R17.2 gives both plugin runtimes an initial inventory and subsequent revisions.

## What the host owns

| Area | Available to a mod | Host code and remaining limits |
| --- | --- | --- |
| Content and rules | Ordered files, gameplay manifests, weapon tables and ordinary enemy variants | [Mounts and data definitions](../../game/src/platform/datapacks.cpp) and [gameplay rules](../../game/src/platform/gameplay_balance.cpp) parse known fields. The [catalog](../../game/src/platform/content_registry.hpp) owns campaign IDs and save validation. There is no public command for registering an item at runtime. |
| Events and scenes | 38 gameplay event kinds and two mode boundaries | [Events](../../game/src/platform/gameplay_events.hpp) → [plugin dispatch](../../game/src/platform/native_plugins.cpp). `KindId` maps IDs explicitly. `Send` delivers copies to DLL callbacks or Wasm via `GM_EVENT`. Filter inside the callback. Events describe completed actions. |
| Actors and floors | Mode serial, floor context on entry, actor slot and generation on spawn and retirement | [Main loop](../../game/src/platform/mainloop.cpp) and [scene](../../game/src/object/event/scene.cpp) own transitions. A slot can be reused. There is no generic spawn, move or destroy request. |
| Bag and equipment | Change notifications and optional supply grants | [Gameplay services](../../game/src/platform/gameplay_services.cpp) take live user objects. Plugins can request 1–9 of four supplies on eligible events. The game checks permission and available capacity, defers the grant, and cancels pending requests on retirement. Equip and remove remain private. |
| Persistence | Campaign counters, profile settings, eight profile words per Wasm plugin | [Content counters](../../game/src/platform/mod_api.hpp), [campaign saves](../../game/src/campaign_save.cpp) and [guest state](../../game/src/platform/native_plugins.cpp) have different ownership. A profile counter spans saves. A campaign record must follow the selected slot. |
| Presentation | Typed settings, asset overrides, plugin cues, town dialogue panels | [Loader](../../game/src/georamod_loader.cpp) draws panels. [Visitors](../../game/src/platform/world_visitors.cpp) resolve Yoga layouts and input. [Audio](../../game/src/audio/mod_cues.cpp) owns voice and memory budgets. Plugins cannot access raw widget pointers. |

## Expeditions as a portability test

The party package supplies a coordinator definition, six placement values, dialogue, poses, assignments and reward weights. [Party policy](../../game/src/platform/party_policy.cpp) dispatches decisions to the standard implementation or an approved Wasm provider. A package can change those decisions within the existing interaction.

The [interaction bridge](../../game/src/luau_runtime.cpp) still resolves Rosé, handles dispatch and calls the reward service. [Companion rules](../../game/src/platform/party_affinity.hpp) cap simultaneous trips at two. [Collection](../../game/src/platform/gameplay_services.cpp) inserts the reward and publishes the result. [Character](../../game/src/object/menu/menuchr.cpp) and [world](../../game/src/object/world/editloop.cpp) code still own the tracker and mine label. R20 adds an independent [world registry](../../game/src/platform/world_packs.cpp) for quest NPCs. They have their own campaign keys and can coexist with the expedition provider.

## Read-only state in R17.2

An approved plugin sets `"read_state": true` in its `native-plugins.json` entry. [The host](../../game/src/platform/native_plugins.cpp) advertises `CT_STATE_READY` independently of reward and audio access. Existing ABI 1 structs and callbacks keep their sizes. See [the public header](../../game/include/georamod_state.h) and [Field Reader](../../examples/native-plugins/field_reader.c).

The [main loop](../../game/src/platform/mainloop.cpp) publishes after gameplay and deferred grants, before autosave. [StateFeed](../../game/src/platform/plugin_state.cpp) copies values on the game thread only when a reader is active. Each changed revision includes player vitals, live pose when available, world and progression fields and every occupied carried or equipped slot. Each reader gets its own copies, up to 64 rows per page. Use the mode ID and cursor to discard stale or incomplete results. The host clears the feed on retirement.

DLLs export `ct_plugin_state_v1`. Wasm guests bind a separate mailbox at initialization and use `GM_STATE_V1`. The host ignores state callback responses. Existing event commands still have their own permission checks. Only load trusted native code. Actual reward capacity and transactions remain the responsibility of gameplay services.

Run `python tools/pc-build/test_plugin_state.py --build <isolated-stage> --data <fixture>/data.zip --clang <WSL-clang>` with a Wasm-enabled Windows build and adjacent data.json. The test creates disposable campaigns, compares both readers with an unmodified run, loads dungeon → Home → town → Home → dungeon and checks the save bytes. It also exercises six invalid registrations and 32 simultaneous readers across 120 full-inventory revisions. The plain `PluginState.*` tests cover empty bags, duplicate weapons, swaps and stale pages.

## Campaign records and transactions

R17.3 uses [campaign binding](../../game/src/campaign_save.cpp) to restore approved plugins from the selected progression object when a campaign starts, loads or rolls back. The host saves a copy under `pc.progression.data.georamod` keyed by plugin ID. It retains unknown IDs, disabled records, content counters and unrelated progression. A failed migration suspends that ID for the current campaign. Profile settings and Wasm profile words remain independent. A new NG+ campaign starts fresh.

The [ABI 1 extension](../../game/include/georamod_campaign.h) uses an optional DLL export and temporary Wasm exchange. Wasm must acknowledge the target schema, so an older guest that ignores unknown phases cannot silently approve a migration. The eight unsigned 32-bit campaign words are available to both runtimes. No retail save structure changes.

R17.4 accepts `allow_inventory` for additions and exact payments of 1–9 supported supplies. `allow_equipment` permits a swap from a known main bag slot to a compatible human slot, excluding fishing rods. The expected item ID identifies the type, not a unique instance. These requests have a separate increasing ID sequence per plugin and mode. The host checks permissions and event context before queueing, then uses [gameplay services](../../game/src/platform/gameplay_services.cpp) at field control. A request is cancelled on retirement. Results use the original ABI 1 callbacks.

## R18 · Registered items

The [loader](../../game/src/platform/datapacks.cpp) validates the optional `items` array with the rest of each gameplay manifest. The [catalog](../../game/src/platform/gamedata.cpp) clones published templates into independent family rows and resolves qualified weapon routes after registration. References use `metadata.id:key`. Missing routes generate warnings and do not occupy picker positions. The existing ABI 1 exchange supports an additional command, `CT_ADD_REGISTERED_V1`, through the inventory permission. The host checks plugin ownership at both queue and delivery.

The [save codec](../../game/src/save_json.cpp) binds each affected slot to its number, key and base under `pc.progression.data.georamod_inventory`. It checks the existing checksum before resolving those bindings. Unknown providers move complete typed records to `georamod_held`. Restoring a record removes it from that list, preserving occupied slots and deferring overflow to a later load. Temporary visual defaults never become inventory. Campaign starter receipts live in `georamod_starters`. No save schema bump or plugin layout change is required. Older builds cannot restore these items.

Run `python tools/pc-build/test_registered_items.py --build STAGE --data FIXTURE/data.zip --sdk SDK` against a disposable stage on the fixture volume. The script uses a hard link for the archive and copies its adjacent data.json. It reads the SDK's Station Forge example. Run `NativeGame.GeoraModRegisteredEquipmentRoundTrip` with `DC2_GAME_SRC` set to the checkout's game/src directory for the multi-provider and full-bag tests.

## R19 · Enemy variants

The public SDK validates `enemies` and `placements` in load order through `tools/chronicle_mod.py check`. The [host parser](../../game/src/platform/datapacks.cpp) independently verifies the active monster registry, inheritance, stats, movement and placement claims before accepting each package. The SDK's offline list of usable base IDs must track changes to the host table.

[Ordinary generation and Dungeon Lab](../../game/src/object/dun/dng_event.cpp) use the same lookup. Each live activation owns a copy of its behavior and a separate [step cursor](../../game/src/object/dun/enemy_behavior.hpp). The [movement hook](../../game/src/object/dun/monster.cpp) changes horizontal intent after the script and before physical collision. It uses the existing target and navigation. The API does not expose actor pointers or change the executable plugin ABI or campaign save format.

Run the [Shore Patrol replay](../../tools/pc-build/test_registered_enemies.py) and [ordinary floor replay](../../tools/verify_enemy_variant.py) as described in the [test guide](gameplay-definitions.md#verification).

## Repeat the R17.5 checks

1. Build the Windows game and tests into a separate stage with Wasm enabled. Run `python -B tools/pc-build/check_georamod_sdk.py --sdk ../GeoraMod` to compare six headers, shared samples, event IDs and bundled packages.
2. Run `python -B tools/pc-build/test_plugin_campaign.py --build <stage> --clang <WSL-clang>`. The fixture creates and overwrites disposable slots with DLL and Wasm Ledger readers, disables both, upgrades, tries downgrades, checks malformed records and tests commands through the game services.
3. Add `--previous <trusted-R17.2-test_plugin_state-output> --data <fixture>/data.zip --saves <copied-json-slots>` for the mixed ABI run. The previous binaries are loaded unchanged. Use a trusted local build only. The harness compares each reader against field values and checks the copied save catalog for changes.
4. Run the native, Wasm, state and audio integration fixtures separately. Use `tools/save_interruptions.py` to run the disabled interruption worker with its required isolated parent harness.

## Original R17.1 acceptance plan

- Negotiate support separately from ABI 1. Preserve the sizes of `ct_event`, `ct_command`, `ct_host`, `ct_plugin` and the Wasm exchange. Unsupported clients must remain usable with existing binaries.
- Capture values on the game thread after campaign load and at a stable point after transactions. Include a mode ID and revision on each bounded page. Reject stale pages after a load, mode change or revision change. Never expose a pointer into live user data.
- Distinguish bag stacks, worn gear, quick slots and overflow. Return item ID, quantity and location. Keep duplicate weapon instances distinguishable. Reuse the game's capacity logic for requests that ask whether a reward fits.
- Start with a DLL and a Wasm reader reporting the same equipped weapon and a known stack from a copied save. Exercise empty and full bags, two copies of the same weapon, an equipment swap and campaign A → Home → B → A. Compare results with the host, reject expired reads and verify that queries do not write saves, consume RNG or grant items.

## Repeat the baseline

From the game checkout, point the check at a trusted SDK checkout. It executes that checkout's Python validator.

~~~powershell
python -B tools/pc-build/check_georamod_sdk.py --sdk ../GeoraMod
~~~

At the A7 checkpoint, four public headers and both sample plugins plus the Field Journal settings matched. All 38 mappings and both lifecycle calls were present. All 17 bundled packages passed the public CLI individually. Some presets intentionally claim overlapping rules. This source check does not prove runtime event delivery or that two competing packages can be enabled together. Use the [native](../../tools/pc-build/test_native_plugins.py), [Wasm](../../tools/pc-build/test_wasm.py) and [audio](../../tools/pc-build/test_mod_audio.py) fixtures for runtime checks.
