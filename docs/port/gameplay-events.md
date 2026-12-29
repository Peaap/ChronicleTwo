# Gameplay events on Windows

The native event API lives in [gameplay_events.hpp](../../game/src/platform/gameplay_events.hpp). Publish a fact after a successful mutation. Keep validation, RNG, authoritative changes and failure handling inside the gameplay service. Do not replay events when loading a save.

## Observe an event

```cpp
int creditedKills = 0;
auto count = [&](const dc2::events::Event &event) noexcept {
    if (event.kind == dc2::events::Kind::MonsterDefeated && event.credited)
        ++creditedKills;
};
dc2::events::Subscription subscription(count);
// Run the scene here. The listener detaches at scope exit.
```

Create and destroy subscriptions on the game thread. The callback must be a non-throwing callable that outlives its subscription. Listener lists are thread-local. Workers must hand results to the game thread before publishing. Events contain values and their references expire when the callback returns.

Delivery is synchronous, newest listener first. A nested publish completes before the outer event continues. Removing a pending listener skips it even during nested delivery. A new listener sees future publishes only. Keep callbacks short and avoid publishing cycles. There is no persistent queue, per-frame polling or allocation in dispatch.

## Producer contracts

| Source | Meaning |
| --- | --- |
| Main loop | FloorEnter carries stage, floor and companion on first control. FloorExit carries the previous stage and floor when the tracked arrival resets or changes. No new floor for a back room. AutosaveSucceeded and AutosaveFailed report completed write attempts. |
| Combat | MonsterHpLost and LethalHit include the attacking weapon and level when available. MonsterDefeated follows the dead-to-inactive transition. Only credited defeats advance main-floor tracking. CharacterDamaged reports integer HP lost. HitKo and Death are separate transitions. |
| Gameplay services | FloorClear follows the once-only clear and companion credit. ItemAcquired reports normal bag insertions and overflow separately. ItemRemoved reports the quantity actually removed through the shared service. EquipmentChanged reports character, slot, new item and old item in target. |
| Claims | RewardGranted reports the actual grant once. ExpeditionCollected follows the member becoming free. BackRoomClaimed follows the chest opening. Count the grant or the source-specific event for a reward, never both. ExpeditionSent reports member and job. |
| Other gameplay | Existing progression, fishing-point, repair, fusion, wear and Spheda instrumentation keeps its original success conditions and quantities. |

Existing direct mutations outside the instrumented paths are not an inventory change log. The event stream cannot reconstruct a save. In particular, a grant reports a successful insertion and the claim-specific event confirms completion of the wider operation.

## Consumers and diagnostics

MainLoop scopes the floor tracker independently of logging. The optional local statistics writer subscribes on successful Begin and detaches at End. Set DC2_GAMEPLAY_STATS=1 for a local CSV in the selected save root. The CSV keeps the existing columns and event names. Event-specific fields such as job and equipment slot are available in native callbacks.

Run NativeGame.GameplayEvents*, NativeGame.GameplayServices* and SaveSlotTest.Statistics* in the native test executable. Use the party-loop and back-floor replays with an isolated save directory to verify clear credit, room claims and reloads.
