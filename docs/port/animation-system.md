# Phase 10 animation system

## Dependency audit

| Owner | Inputs and consumers | Decision |
| --- | --- | --- |
| `CCharacter2::NormalDrive` in `object/character/character.cpp` | Script and sequence status, hold flags, action transitions, entry effects and paired fields | Keep the simulation clock. Pass fractional source frames to the blender. Single-frame actions have zero progress. |
| `character_motion.cpp` and `platform/model_assets.cpp` | Arena-stamped action sets, glTF transforms, morph weights and auxiliary channels | Reuse the native sampler and its authored STEP, cubic and quaternion rules. An additional animation runtime would duplicate clip conversion and pose ownership. |
| `object/world/editctrl.cpp` and `object/dun/actionchara.cpp` | Stick magnitude, grounded state, nearby villagers, validated dungeon targets and local collision polygons | Observe on the game thread. Keep only the resulting scalar values and a rig identity. Never hold a target or polygon pointer between updates. |
| `CCharacter2::Step` and `SePlay` | Footstep cues, audio cooldowns, equipment, effects and gameplay events | Use forward cue crossings for visual foot contact. Audio and combat own their existing triggers. |
| `Draw`, `DrawDirect` and `mgCFrame` | Mutable skeleton also read by collision, attachments and scripts | Scope leg, spine and neck rotations to the draw. Restore local transforms and SRT flags in reverse order and invalidate world transforms. |
| `render/mg_texture.cpp` and `render/mg_tanime.cpp` | Deferred texture restoration, per-field sampling, scripted expression tracks | Limit the alert overlay to the current player block and render field. Only use the authored neutral open-eye phase. Never enable groups or advance a second clock. |

## Runtime behavior

The town and dungeon controllers retain their walk/run thresholds of 0.80 and 0.65.
The visual blend spans 0.15 on either side. A free walk/run transition within
one motion set carries normalized stride and playback step into the next loop.
Other transitions use a smooth weight except during events and sequences.
Scripts still determine action completion. Character movement and camera code
do not read a procedural turning angle.

`player_pose.hpp` and `character_motion.cpp` implement separate lower and
upper body adjustments for the active player. Each supported foot probes local
terrain at the ankle. Reject a step of eight world units or more and limit
correction to three down or four up. A two-bone solve respects limb length,
uses the authored knee plane and counter-rotates the ankle. The lower foot
at an authored step cue gets a brief plant weight. The spine shares 18% of
look yaw with the neck taking the rest. Yaw is limited to 0.52 radians and
pitch to 0.18. Running reduces attention. No root movement is added.

Pose observations expire after two ticks. Rig retirement and registry reset
clear the state. Missing joints, missing clips, missing face groups and
degenerate limbs skip their respective adjustments. The scope is player
idle, battle idle and free locomotion. This does not retarget monster rigs,
author new clips, or create independent upper-body attack timelines.

## Verification

Run the Windows test executable with `--gtest_filter=AnimationPose.*:NativeCharacterRetail.*:CharacterMotionTiming.*:MgTanime*.*:MgTextureAnime.*`.
For a diagnostic run set `DC2_TRACE_POSE=1`. Inspect pose, pose-draw,
pose-leg, pose-contact and pose-expression records. Expression records
count texture groups and can occur several times per field.

The isolated native 60 Hz run used seed 1234 and offscreen 640×360 output.
Town 10 and dungeon 3 floor 1 replayed a stationary start, rising analog
input and a direction change. The town reported 28 leg corrections and
11 contact cues. The dungeon reported eight contacts, head tracking and
the battle expression. An extended idle replay exercised intermittent
expression suppression. Texture traces cannot establish visual quality
in a close-up.

Across 16 test filters, 809 distinct cases passed with no failures or skips.
All 17 copied save fixtures retained their hashes. Matched Phase 9 and 10
combat replays for Max and Monica produced identical damage and wear events
and matching enemy HP across 10,032 samples. The dense dungeon and four
camera replays completed. The party loop cleared 18 enemies, saved and
reloaded with one floor clear and one training credit. These checks use
scripted input. Physical controller feel and full story coverage remain
outside this test set.
