# Windows-native backend roadmap

The initial audit grouped animation, combat and AI into one milestone.
The implementation plan split the work after Phase 4. Phase numbers below
follow the implementation sequence. The regular Windows client now includes the tested work from phases 12 through 18, 20 and 23.
The verification limits below still apply before release.

## Where the original work went

| Phase | Implementation area |
| --- | --- |
| 0–2 | Regression baseline, asynchronous loading, session and object ownership |
| 3–5 | Game data registry, save validation, gameplay services and content limits |
| 6 | [Gameplay events](gameplay-events.md) |
| 7 | [World and scene transitions](world-session.md) |
| 8 | [Actor identity and lifetime](actor-management.md) |
| 9 | [Job scheduling](job-system.md) |
| 10 | [Animation and pose evaluation](animation-system.md) |
| 11 | [Physics and collision queries](physics-collision.md) |

## Phase 12 — Monster behavior and navigation

Observation, decisions and movement have separate responsibilities.

### Dependency audit

- `CMonsterMan::ThinkHost` in `game/src/object/dun/monster.cpp` resolves
  the scene target and samples positions. With no target it skips this
  visibility check. Dead actors bypass the visibility early-out. Preserve
  both exceptions until their script consumers have explicit tests.
- `CAutoMapGen::GetNaviDistance` in `automap.cpp` reads a depth-limited
  grid. A negative result gates activation. Zero can also mean disabled
  navigation. A positive value does not replace direct target distance.
  The cached distance also drives priority sorting and nearest-monster queries.
- `monster_perception.hpp` now owns that distance rule and the view
  transition decision. `CActiveMonster::CheckView` applies the result.
  Initial placement ignores priority. Later entry requires a free priority
  slot and distance strictly below the clip radius. Exit permits 30 extra
  world units. The host advances fades and owns the update clock.
- `game/src/script/actscript.cpp` exposes `CActionChara::GetTargetDist`
  from `actionchara.cpp`. This separate query returns direct distance or
  -1 for a missing target. Keep the navigation sentinel out of scripts.
  `game/src/luau/lib/monster/sense.luau` also checks flight clearance and height.
- `CMonsterMan::MoveUnit` applies collision through `MoveCheck`.
  `CActionChara::MonsterMoveIF` reads player input. Keep that path
  separate from autonomous steering.


### Behavior and routing

- `monster_ai.hpp` defines pursuit, flight, dodge and Living Armor decisions.
  Native chase resolves the target on each call. The existing scripts still
  own waits, attack sequences and encounter-specific choreography.
- `navigation.hpp` supplies a bounded breadth-first distance field and
  shared wall checks for both floor traversal and monster steering. The
  grid invalidates on storage replacement or gate changes. Ground enemies
  can take a waypoint around a blocked approach. Flying actors and bosses
  retain their own movement rules. Terrain height remains with collision.
- Set `DC2_TRACE_AI=1` for tick, slot, generation, monster ID, target, view,
  program, request, HP, boss flag, speed and XYZ. Compare lifetimes by
  first occurrence within a slot. Never use a trace ordinal as a runtime ID.
- Tests cover visibility boundaries, stale targets, priority, flight,
  route refresh, gates and slot reuse. The samples below do not measure
  time stuck across every generated floor or every enemy archetype.

## Phase 13 — Combat and attack lifetime

`object/dun/combat.hpp` handles window transitions, lunge displacement,
damage primitive initialization and release. A binding now captures its
generation after SetDamage initializes the pool slot. Character, monster
and effect code share these rules. Existing animation programs still
choose their attacks. Regression checks cover split steps, expired
bindings, reuse and owner cleanup.

## Phase 14 — Native script interfaces

`platform/script_gameplay.hpp` and the VM host expose swing coverage,
chain timing, delivery checks, dialogue timing and camera offsets.
The action helpers, recruitment scripts and camera helpers use this bridge.
Generated declarations and script probes cover the new interfaces.
Ship the scripts together with the executable. The migration is incremental.
A full story playthrough and every recruitment flag remain unverified.

## Phase 15 — Materials and texture residency

`render/mg_visual.cpp` validates material lookup and records submission
classes. These describe enabled render state, not pixel opacity.
`render/mg_texture.cpp` maintains a reverse image index on publication
and release. Use `KZ_TEXTURE_TRACE=1` to inspect materials, upload time,
waits and residency. In the clear and reload processes the upload/release
totals were 291/162 and 165/36. Both ended with a difference of 129.
The isolated GPU teardown case balanced 25/25. These counts alone cannot
prove stable VRAM usage over a long session.

## Phase 16 — Effects and lighting

Run `python tools/effect_conversion.py --data path/to/data.zip --out local.json`.
Keep its output local. Pack and emitter hashes must match the
[effects audit](../effects/windows-native-audit.md). The converter examined
254 script records and 54 emitter occurrences. It produced nine unique
sprite templates covering 12 occurrences. The remaining 42 require manual
review. Gameplay calls, audio, child effects, command order and randomness
remain host responsibilities.

Keep native rendering for now. The JSON is an intermediate description,
not an Effekseer project. Before adopting a second renderer, author a
candidate in the [Effekseer editor](https://effekseer.github.io/Helps/18x/Tool/en/ToolReference/index.html)
and compare depth, blending, timing and GPU cost side by side.
`script/effscript.cpp` now computes shared lighting per sprite batch.
The native effect path preserves the prior subtract-mode fallback.

## Phase 17 — Mod API and save extensions

[Module guide](native-modules.md). API 1 validates manifests in load
order and exposes event counters through native code. The save envelope
preserves absent modules and unfamiliar versions. A folder and a stored
ZIP recorded one clear and 18 credited kills in the same disposable save.
Missing-module recovery and incompatible versions have automated coverage.
The checker rejects unsupported Deflate compression.

## Isolated verification

WSL2 Windows build, 834 passing tests, 17 unchanged fixture hashes.
All literal imports resolved across 1711 script modules. 25 probe groups
passed and 1705 additional modules compiled. Four API checks passed.
A separate dungeon 1 floor 4 run killed 16 enemies and two mimics, then
reloaded with exactly one clear and one training credit.

Seven offscreen replay pairs used seed 1234, native 60 Hz, invincibility,
640 by 360 output and 0.75 render scale. The comparison build already
included the first perception slice. These are regression checks against
that baseline. Screenshots, recorded HP, hit/recovery rows and gameplay
events matched wherever emitted. The boss event had no HP trace.
The only raw AI difference was generation 124 versus 126 for slot 1
in 68 boss samples. Spawn order and all other fields matched.
Extension warnings 83 in the dense room and 723 in the boss event
also appeared in the baseline.

| Replay | Frames | Check |
| --- | ---: | --- |
| Dungeon 3 floor 1, weapon IDs 20 and 60 | 240 each | Attack inputs, hits and movement |
| Same floor, held attack | 420 | Held input and recovery, charge state not independently logged |
| Same floor, dense roster | 460 | 33 slots and 14784 actor samples |
| Dense with extra traces off | 360 | Update cost |
| Event 21020 | 600 | Two actors and 346 samples |
| Dungeon 5 floor 2 | 500 | Later floor and 458 actor samples |

Median of logged window mean update times in the dense replay rose from
40.15 to 41.84 ms with tracing. With extra traces off it went from 26.71
to 27.01 ms across eight windows per build. Both exceed 16.67 ms in this
stress case. This is game update time in a shared environment. No isolated
GPU performance gain or sustained 60 FPS claim follows from this sample.

Keep profiles separate. The running client and regular build have not
been updated by this test pass.

## Second backend roadmap

Phase numbers identify scope. Delivery order is 18 and the automation
foundation of 28 together, then 20, 23, 21, 22, 19, 24, 25, 26 and 27.
Run 29 alongside each migration. Keep production staging separate.

| Phase | Status | Work and acceptance |
| --- | --- | --- |
| 18 | Installed locally | Profile dense and ordinary simulation, isolate expensive work, benchmark serial and parallel execution, preserve replay results. Target 16.67 ms at 60 Hz in the dense fixture. |
| 19 | Verified in isolation | [Monster combat component](gameplay-definitions.md#runtime-boundary) on scene handles. Tested capacity, 256 slot reuses, suspension, retirement and scene teardown. |
| 20 | Installed locally | [Scene memory](scene-memory.md) tracks lifetime and high water marks. The 30-round, 120-checkpoint dungeon and town regression passed. |
| 21 | Verified in isolation | [Asset database and content pipeline](asset-database.md) with stable IDs, dependency validation and incremental builds. Native coordinator import, missing references and seven replay comparisons passed. |
| 22 | Verified in isolation | [GeoraMod gameplay definitions](gameplay-definitions.md) with inheritance and conflict checks. A data-only Corsair Captain changed from 300 to 387 HP on one binary. Invalid cycles fell back to regular enemies. |
| 23 | Installed locally | [Save migration and recovery](save-recovery.md) passed 22 campaign round trips, 10 interruption cases and missing-content checks. |
| 24 | Proposed | Expand the native extension API in stages with version, trust and lifecycle checks. Keep data packs non-executable. |
| 25 | Proposed | Event-driven quests, objective persistence and world conditions. Verify one-time rewards across reloads. |
| 26 | Proposed | Separate floor graph, validation and placement. Batch-check deterministic reachability of keys, gates, exits and back rooms. |
| 27 | Proposed | Audit audio streaming, mixing, spatialization and hotplug. Verify recovery during playback without stalls or lost cues. |
| 28 | Automation foundation implemented | Isolated replay capture, comparison, timing reports and regression checks. Extend with content-specific suites as systems migrate. |
| 29 | Ongoing audit | Classify reachable stubs, global owners, legacy pools and compatibility shims. Require native replacements and regression evidence before removal. |

Library candidates require a measured need and compatibility review.
The roadmap does not authorize a dependency or renderer replacement.

### Phase 18 and 28 implementation

[Offline replay and native suite guide](backend-replay.md). The replay
runner isolates performance measurements from verbose gameplay comparisons.
The original stress test logged every live monster each field. Disabling
that output changes the measurement, so do not compare the earlier 27.01 ms
directly to the new results.

Initial inclusive CPU profiling identified about 6.2 ms for posed shadow
construction, 2.2 ms for monster scripts and 1.3 ms for monster movement
collision. Prioritize parallel shadow geometry over parallelizing script
callbacks. A bounded snapshot of caster data is sufficient. No second copy
of the whole scene is required. Actor validation now reuses successful
resource checks on the same thread while the arena and mapping epochs
match. No writable metadata or references are cached. Preserve target,
collision and RNG order. Reconsider moving those systems to jobs only with
a separate measured benefit and equivalent replay results.

Two alternating serial/parallel pairs, seed 1234, 33 monsters, dungeon 3
floor 1, 640 by 360 offscreen, render scale 0.75, using the same executable
and live machine. Both sides use the same liveness cache and suppress the
per-actor text dump. The comparison isolates the shadow queue.

| Pair | Serial update median / p95 (ms) | Parallel update median / p95 (ms) |
| --- | --- | --- |
| Serial first | 16.16 / 18.78 | 13.34 / 16.13 |
| Parallel first | 16.24 / 20.67 | 14.53 / 18.31 |

Updates over 16.67 ms fell from 288 of 746 to 55 of 726. Both parallel
medians meet the update target. The worse p95 and total busy time still
require work before claiming sustained 60 FPS at this density. The candidate busy medians were 17.38 and 18.60 ms, including work after
the update. In ordinary combat, the candidate updates took 4.12 and 3.87
ms at the median with no measured update over budget. A separate zone
capture recorded 4.76 ms of summed worker time per tick for shadow
geometry and 1.03 ms on the caller for geometry plus joining. These
overlap and must not be added together. The scene
is deliberately more crowded than an ordinary floor. Full on-screen
presentation under normal play has not been profiled in this pass.

The two weapon fixtures, held attack, dense room, boss event, later floor
and town walk matched the instrumented pre-change build on the recorded
traces, events and final image. Existing extension warnings remain tracked.
The expanded presentation suite exposed stale previous and last display
lists when reinitializing the renderer in one process. mgInit now drops
both references before the first new tick. The WSL-built event argument
tests use DC2_GAME_SRC for fixture discovery on Windows. No deployment
to the regular build is part of these checks.
