# Phase 11 physics and collision

## Dependency audit and choice of solver

The existing player, attack and object paths each have their own gameplay
owner. The scene supplies nearby triangles and the game applies masks,
material attributes, water events and script-controlled hit windows.
[Jolt Physics](https://github.com/jrouwe/JoltPhysics) is a candidate for a future
system with multiple interacting rigid bodies. The present problems involve
queries against existing triangles, character hit volumes and constrained
vertices. These can use the current data directly. No additional physics
world, asset conversion, persistent body IDs or save changes are required.
Jolt was evaluated architecturally only.

| Owner | Dependency identified before implementation | Change |
| --- | --- | --- |
| `platform/gameutil.cpp` Â· `MoveCheck` | Both support probes used the candidate XZ even after a wall correction. General foot queries accepted nearly vertical and inverted surfaces. | Recheck support at the corrected position. Walking requires normalized upward Y of at least 0.5, consistent with the step landing rule. Other ground queries retain their original filter. |
| `object/world/editctrl.cpp` | Only the dungeon player opted into the stair clearance checks. | Enable the same checks for free town movement outside water and scripted events. Keep map-specific ignore masks. |
| `object/dun/colprim.cpp` Â· `CColPrim::IsHit` | The sampled trail can skip a target between the old and new positions. | Preserve existing contacts and check gaps for authored trails after activation. Reuse target masks, radius scaling and single-hit bookkeeping. |
| `object/dun/dng_object.cpp` | Rocket, laser and machine gun tested from destination to origin. The closest intersection could be the far wall. | Collect triangles across the whole flight segment and query in travel order. Place rocket and laser bursts and machine gun sparks at impact. |
| `object/world/pot.cpp` | A fixed query around a pot could omit moving debris. Fragments could start a new step exactly on a previous contact plane. | Include projected flight, bias rebounds to the incoming side and let slow fragments rest until the existing fade. Keep thrown-object damage, break events and water effects with their original owners. |
| `object/character/dynamicanime.cpp` | Friction from noncontacts affected a collision. Coincident constraints and collapsed pipe radii could produce undefined directions. | Apply friction only from contacts. Skip degenerate constraints and provide a deterministic escape for vertices on the cylinder axis. |

## Sweep limits

`physics_query.hpp` is allocation-free. A moving point uses the closest point
on its path. For a blade, test both endpoint paths, then subdivide the
time interval using the midpoint segment and maximum endpoint displacement
to exclude unreachable intervals. A hit requires a sampled contact. The
interior search stops after ten levels or below 0.001 world units of travel.
It approximates linearly moving endpoints against the target's current
sphere, so grazing contacts between samples and motion of both bodies are
not solved exactly. It does not reconstruct unobserved arcs or predict hits.

Projectiles retain the game's centerline terrain tests and polygon budgets.
Dynamic objects here are the current throwable pots, boxes, rocks and their
fragments. The game does not gain arbitrary stackable rigid bodies.

## Reproduction

Run the Windows test binary with
`--gtest_filter=Physics11.*:VerticalCollision.*:CollisionAsm.*:ProjectileStride.*:MachineGun.*:DungeonEffectsTiming.*`.
Use seed 1234, native 60 Hz and separate test profiles for offscreen checks.
For combat compare per-tick enemy HP, weapon wear and gameplay event order
against Phase 10. Exclude wall-clock timestamps. For traversal, inspect
`DC2_TRACE_LOCOMOTION=1` alongside the screenshots. A successful launch
alone does not establish that the player moved or stayed grounded.

## Phase 11 lab results

The Windows build passed 854 distinct automated cases, including eight new
physics tests. The 17 copied save fixtures were byte-identical after the run.
On matched Max and Monica runs, all 10,032 per-tick enemy HP observations
and the damage and wear events agreed with Phase 10. The separate wrench
and hammer replay passed in Original and Enhanced. An 18-enemy clear and
reload gave exactly one floor clear and one training credit.

| Dungeon index | Floor argument | Grounded samples | Approximate distance traveled |
| --- | --- | ---: | ---: |
| 0 | 3 in Dungeon Lab | 217/217 | 487 |
| 1 | 4 | 216/216 | 481 |
| 2 | 1 | 216/216 | 415 |
| 3 | 1 | 338/338 | 393 |
| 4 | 1 | 201/201 | 530 |
| 5 | 1 | 199/199 | 487 |
| 6 | 2 | 211/211 | 369 |

These are short grounded routes. The Channel tutorial and the Zelmite
opening interrupted the initial runs. Use Dungeon Lab for the Channel and
move away from the train on Zelmite floor 2. The stair, low ceiling and
wall-on-slope cases use synthetic geometry. The checks do not cover every
floor, physical gamepad feel or every Ridepod weapon in live combat.
