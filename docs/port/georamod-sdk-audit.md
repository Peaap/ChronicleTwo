# R17 · GeoraMod SDK audit

The development client exposes enough information to react to a pickup. It cannot tell a plugin what the bag contained before that pickup when the player loaded an existing campaign. Start R17 with read-only queries so both plugin runtimes can establish the same initial state.

## What the host owns

| Area | Available to a mod | Host code and remaining limits |
| --- | --- | --- |
| Content and rules | Ordered files, gameplay manifests, weapon tables and ordinary enemy variants | [Mounts and data definitions](../../game/src/platform/datapacks.cpp) and [gameplay rules](../../game/src/platform/gameplay_balance.cpp) parse known fields. The [catalog](../../game/src/platform/content_registry.hpp) owns campaign IDs and save validation. There is no public command for registering an item at runtime. |
| Events and scenes | 38 gameplay event kinds and two mode boundaries | [Events](../../game/src/platform/gameplay_events.hpp) → [plugin dispatch](../../game/src/platform/native_plugins.cpp). `KindId` maps IDs explicitly. `Send` delivers copies to DLL callbacks or Wasm via `GM_EVENT`. Filter inside the callback. Events describe completed actions. |
| Actors and floors | Mode serial, floor context on entry, actor slot and generation on spawn and retirement | [Main loop](../../game/src/platform/mainloop.cpp) and [scene](../../game/src/object/event/scene.cpp) own transitions. A slot can be reused. There is no generic spawn, move or destroy request. |
| Bag and equipment | Change notifications and optional supply grants | [Gameplay services](../../game/src/platform/gameplay_services.cpp) take live user objects. Plugins can request 1–9 of four supplies on eligible events. The game checks permission and available capacity, defers the grant, and cancels pending requests on retirement. Equip and remove remain private. |
| Persistence | Campaign counters, profile settings, eight profile words per Wasm plugin | [Content counters](../../game/src/platform/mod_api.hpp), [campaign saves](../../game/src/campaign_save.cpp) and [guest state](../../game/src/platform/native_plugins.cpp) have different ownership. A profile counter spans saves. A campaign record must follow the selected slot. |
| Presentation | Typed settings, asset overrides, plugin cues | [Loader](../../game/src/georamod_loader.cpp) owns controls. [Audio](../../game/src/audio/mod_cues.cpp) owns voice and memory budgets. A callback can return one command. No public Yoga widget registration exists. |

## Expeditions as a portability test

The party package supplies a coordinator definition, six placement values, dialogue, poses, assignments and reward weights. [Party policy](../../game/src/platform/party_policy.cpp) dispatches decisions to the standard implementation or an approved Wasm provider. A package can change those decisions within the existing interaction.

The [interaction bridge](../../game/src/luau_runtime.cpp) still resolves the coordinator, handles dispatch and calls the reward service. [Companion rules](../../game/src/platform/party_affinity.hpp) cap simultaneous trips at two. [Collection](../../game/src/platform/gameplay_services.cpp) inserts the reward and publishes the result. [Character](../../game/src/object/menu/menuchr.cpp) and [world](../../game/src/object/world/editloop.cpp) code still own the tracker and mine label. An unrelated second NPC cannot yet register its own interaction through this interface.

## Proposed read-only extension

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
