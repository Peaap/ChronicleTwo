# Playable world and scene transitions

The game thread owns a single dc2::world::Session() in game/src/object/world/world_session.hpp. CScene owns map slots, CEditMap objects and request storage. The session holds IDs, a non-owning request identity and playable arrivals. Never persist pointers or loading state to a save.

## Lifetime order

Palm Brinks uses main map slot 0 and submap slot 1. Main map, main villagers, submap and sub-villagers occupy stacks 1 through 4 respectively. ClearStack(n) also rebinds every higher stack. Detach dependants first. In particular, deleting main villagers after loading a shop invalidates the shop. Remember the exterior submap ID before replacing it and keep it through nested rooms.

## Entry and streaming

- EditMapJump validates the name and cancels the previous stream before arena reuse. MapJump commits the new map and area to the scene and save only after a live map loads. The old exterior cannot be rolled back once the shared arena is reused.
- LoadSubMap retires the previous slot. Synchronous loads commit immediately on success. A deferred request leaves the live submap at -1 until completion. Its identity includes the CScene, parent ID, slot and weak reference to the original read storage. The scene loader also checks the producing arena generation.
- StepSubmap is the only edit-loop pump. Normal movement polls once per tick. At existing hard boundaries FinishBackgroundReads waits for worker results before finishing the map stages on the game thread. No additional worker writes to scene objects. A retired request cannot activate its replacement. Completion consumes the ticket before loading villagers and initializing events.
- Interior entry first settles any pending exterior request. A failed replacement returns to the exterior. The normal exit restores the saved submap if available, then sets up its NPCs and events. Time, Georama edits, door transforms, scripts and music still use their authored code paths.

## Dungeon visits

The first controllable frame starts a visit keyed by stage and floor. Trial and back-room frames cannot start another visit. Mode reset ends the visit even with autosave disabled. A failed entry write retains its document and retries after 180 eligible ticks. The floor generator, rewards, saved spawn and event log retain their own responsibilities. No save migration is required.

## Regression checks

Run SceneLoadMapBuffer.* and SceneDeleteMap.* in darkchronicle_tests. For an integration check start in Palm Brinks, stream Station, Square, Residence and Park, enter Cedric's Shop, switch to Polly's Bakery, return to Park, cancel a Station request and jump to Square. Verify the active slot, loaded map name and saved IDs together. Test with background processing enabled and disabled. Check both a fresh visit and a reloaded full-bag back room for a single payout.
