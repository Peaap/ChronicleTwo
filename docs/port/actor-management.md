# Phase 8 — actor management

The [world session](world-session.md) tracks playable scenes. Each scene owns its actor registry through the scene view state. The game thread manages it. Models, script memory and collision storage remain with their existing owners.

## Where identities can change

| Path | What can go wrong | Guard |
| --- | --- | --- |
| Scene assignment and script slot copies | The same number names a different character | Capture a generation and a weak character view. Recheck both before use. |
| Villager routes and poses | A temporary actor takes over a resident's schedule | Attach the villager number to the current assignment. |
| Player lock and HUD | A replacement inherits the previous target | Resolve the previous target before updating selection. |
| Dungeon population | Duplicate retirement counts, sparse slots or truncated placement lists | Track occupancy per active slot and retain a dynamic placement roster. |
| Chests and mimics | A script opens the wrong chest after a room switch | SelectChest binds the index and identity together. Rebind after restoration. |
| Attack effects and thrown objects | A delayed cleanup deletes a new attack in the same slot | AttackBinding checks the collision pool generation. Reuse or pool reset invalidates it. |

## Using the registry

Keep numeric slots at the script boundary. For references retained across ticks, capture an EntityHandle from CScene::Actors() and resolve it again before accessing the character. A handle does not extend a lifetime. A retiring actor cannot be recaptured until its assignment changes. Suspension is distinct from rendering visibility. Reacquire the registry after replacing a scene.

ActorChanges::Sync compares committed assignments at the simulation boundary. It reports retirement before replacement in each slot and drains old identities on reset. Events describe assignment changes, so a spawn and retirement within the same interval can be invisible to subscribers. Actor events stay out of the player statistics CSV.

Runtime generations are process-local. Do not store them in saves or reuse them for persistent progression. Existing save records and script IDs are unchanged. The dynamic roster removes the old 32-entry placement cutoff. Scene slots, collision capacity, loaded models and the 96-slot monster pool still bound simultaneous activity. This layer works with those pools without duplicating ownership in a second entity system.

## Regression checks

Run ActorRegistry.*, MonsterViews.*, MonsterMapLink.*, MoreMonsters/*, CollisionAsm.*, CameraMouse.* and CameraStick.* at native 60 Hz. Check a mimic clear, party training on return, a locked back gate, full inventory and a saved revisit. Use separate profiles for offscreen tests.

For forward drift, start in dungeon:3:1 with seed 1234 and DC2_TRACE_LOCOMOTION=1. Hold right for 24 ticks from tick 160, then hold forward until tick 310. Repeat with three neutral ticks before forward. Compare unwrapped camera yaw during forward travel. Check steering separately from actual displacement since walls can redirect the latter. For keyboard and mouse, the travel heading holds the visible direction through incidental camera movement while retaining the stick vector. Deliberate camera input, reset, lock-on and scene changes release it.

When the active input is a PS5 controller, town and dungeon movement use
the live camera yaw. The original follow and reset path controls the orbit.
Switching back to mouse or keyboard restores the stabilized path. The
selection follows the input device detected by SDL.
