# Windows-native Luau effect timing audit

Source working tree based on `5b4c840eff`. Scope is all 254 modules classified as effect scripts by `game/src/luau_runtime.cpp:105–115`, including nested packs and the shared VM, timing, motion and particle helpers. This is a script audit of the current engine. No Effekseer changes or game edits.

## Diagnosis

Git history establishes how the conversion missed two distinct cases. `git show c1a9a782 -- '*/sun_warp*.luau' '*/monster_heal.luau' '*/ember_sparks.luau'` shows the original edits before the source tree moved. The commit touched 253 of 254 current module paths under the former `port/src/luau` root. The remaining `dungeon/eff_script/treasure_chest_explosion` uses `motion.wait_until_finished` which polls every field. Counting changed files or helper calls does not establish visual cadence.

| Priority and effect | What changed and what the paired probe observed | Recommended check or correction |
|---|---|---|
| High • [Sun warp](../../game/src/luau/dungeon/eff_script/sun_warp.luau#L31) base 127 | `vm.wait()` became `vm.wait(nil, true)`. The fixed 36 iterations stayed. 36 owner samples last 36 authored frames at 30 Hz and only 18 at 60 Hz. The final collision cleanup call advances with the loop. | Keep field updates, accumulate elapsed authored units until 36. Expect 72 native samples in 1.2 seconds. Verify cleanup against Sun's teleport and check whether a collision actually exists. |
| High • [Static Sun warp](../../game/src/luau/dungeon/eff_script/sun_warp_static.luau#L29) base 128 | Same fixed-count error in a stationary effect. 1.2 seconds becomes 0.6. | Use a duration wait of 36 authored frames. Check the teleport reveal in the map event as well as combat. |
| High • [Ember sparks](../../game/src/luau/dungeon/eff_script/ember_sparks.luau#L80) base 68 | `vm.wait()` became `timing.wait_frames(1)`. Eight sprites move +0.8 Y per iteration. Exactly 20 updates at both rates in 20 authored frames. | Use a field wait and scale displacement by elapsed time. Expect 40 steps of +0.4 with +16 total at normal speed. Preserve the initial wait, visibility, random setup and color velocity. |
| High • [Monster heal](../../game/src/luau/dungeon/eff_script/monster_heal.luau#L23) base 164 | Same wait replacement inside an attachment loop. Only 90 position samples in three seconds, even when target positions change every field. | Resample the live entry transform every field for 90 authored frames. Expect 180 samples, with the model's motion speed left alone. |
| Medium • [Rafflesia pollen sub](../../game/src/luau/dungeon/eff_script/rafflesia_pollen_sub.luau#L79) base 10 | `(frame + step - 1) % 2 == 0` fires at 0,2,…120 versus 0.5,2.5,…118.5. Both loops end at 120. The probe records 61 versus 60 calls at line 92. The rotation then overwrites the sampled value. | Decide whether the terminal spore should exist. Align the cue phase and RNG count together. Check visibility before removing a terminal cue. |
| Review • [Muzzle flash](../../game/src/luau/dungeon/eff_script/muzzle_flash.luau#L75), including article copy | Default flash expands fractionally while glow changes on integer boundaries. The custom branch uses a separate integer gate. | Compare the short light pulse. Smoothing a flash can change peak brightness. Preserve authored peaks if smoothing is desired. |

The loader translates glTF seconds to 30-unit motion time (`model_assets.cpp:2377,2503,3255`). The installed b06a_warp action spans 0.6 raw glTF seconds and its character KEY specifies 0.55. The recover action also spans 0.6 with a 0.2 KEY. These are playback inputs, not script lifetimes. Both warp scripts set the motion without overriding its step. Verify the last visible pose and alpha in the game before asserting how much of the clip disappears.

### Real call sites for a playtest

* [Sun](../../game/src/luau/dungeon/monster/sun.luau#L112) starts the owner-following warp at lines 112 and 1341. [Dark Element](../../game/src/luau/dungeon/monster/dark_element.luau#L840) and [F04 event](../../game/src/luau/map/f/f04/f04_5.luau#L107) create the static variant. Compare owner departure, fade, disappearance and reappearance.
* [MGuil fireball](../../game/src/luau/dungeon/eff_script/mguil_fireball_3.luau#L133) creates the sparks at 133 and 240. Compare the same sprite's Y at consecutive ticks, independently of its alpha.
* [Priest of Rama](../../game/src/luau/dungeon/monster/priest_of_rama.luau#L135) creates the heal. Track an entry that moves, since a stationary target hides the issue. [Normal heal](../../game/src/luau/dungeon/eff_script/normal_heal.luau#L139) is separate.
* [Rafflesia parent](../../game/src/luau/dungeon/eff_script/rafflesia_pollen.luau#L69) starts the child. Record spore births and subsequent RNG consumption across multiple children.

## Probe results

The [runner](../../tools/audit_effect_timing.py) bundles the actual Luau sources in memory with the [synthetic host](../../tools/effect_timing_host.luau). Luau 0.740 CLI ran in WSL. Each test starts a fresh coroutine, calls the corresponding function and consumes actual yields. A field yield advances 1 or 0.5 authored units, other suspensions advance 1. Timestamps are relative to entry, so they omit engine scheduling before start and after return.

| Start-handler pairs | Count |
|---|---:|
| Equal completion time | 642 |
| Difference of one native tick (16.67 ms) | 27 |
| Difference of 18 authored frames (600 ms) | 6 |
| Both reached the 180 authored frame observation limit | 87 |
| Total pairs | 762 |

The 762 pairs are three scenarios for each of 254 modules, or 1,524 executions. Of 254 modules, 205 completed at the same time under all scenarios, 16 had differences, and 37 reached the limit at least once. Four appear in both the difference and limit groups. A cap is inconclusive and expected for persistent or externally stopped effects. The 11 nonempty finish handlers were also run independently under two scenarios each. All 22 pairs returned at matching times, including both thrown-item and both Monica charge paths. Total executions including finishes were 1,568. Empty setup methods require no timing simulation.

The 14 modules with only a one-tick discrepancy are both wine_barrel_shell copies, dark_element_beam_launch, demon_beam_line_2, fire_pillar_blast, griffon_cross_cutter, mguil_fire_pillar, four monster pillars (holy, ice, thunder, water), pol_jet_flame, robot_missile and sun_rose. Inspect inclusive loop ends and collision, sound or child-spawn boundaries. The pillar scripts poll motion progress, which is synthetic here. A native tick of difference may reflect more precise threshold sampling.

### Which waits matter

* 191 modules directly yield on fields and read the fractional step. Another 17 yield on fields without reading step. This includes both warp bugs and model completion polls. Of the 46 others, 30 use only the timing helper for waits, 15 use timing plus motion completion, and one uses only motion completion.
* 63 modules contain 65 `timing.wait_frames(1)` sites. A model-only loop like `monster_heal_cast` has no repeated position write. `gun_bullet:153` delays a fade whose intensity then advances fractionally. The three `monica_lightning_hit` versions select streak textures and blink events at authored intervals. `train_smoke` and `monster_generic_smoke` schedule bursts. Changing the shared helper to wait half as long would shorten lifetimes and alter event rates.
* All 18 `math.floor(frame)` modules showed at least one `set_effect_character_position` site with adjacent field writes. `final_bomb_shot:137` issued 90 versus 180 position writes on the unobstructed path. Discrete acceleration samples can still produce continuous movement. This count alone does not prove identical trajectories.
* 109 modules showed repeated field writes only, 24 showed field and slower writes, 23 slower writes only, and 98 neither, using the transform API subset in the runner. Each classification requires three distinct timestamps at one site. A minimum gap only proves at least one interval. In particular, repositioning a new shell casing every 15 frames, assigning fresh rain particles and setting up charge sparkles are distinct from moving an existing sprite. Native movement can continue between script writes.
* 108 modules changed combat API counts. 99 changed hit polling and 80 changed shape updates, with overlap. No observed per-site change in counts for collision creation/deletion, damage setup, sound playback or child creation. Timing still differed in some cases. No conclusion about actual damage follows from mocked hit tests.
* 12 module paths changed random call counts. In addition to pollen, inspect Monica fire, ice and lightning shots across the article, menu and dungeon copies, event_monica_fire_bolt and giltoni2_fire_bolt. These include gated trail emissions close to impact. Check seeded trajectories before modifying RNG gates. `effscript.cpp:1647–1652` uses rand().

## Runtime and limits

`game/src/platform/native_60.hpp:16–51` and `event_clock.hpp:13–22` define the normal 0.5 fraction for a two-field authored frame. Scene tick overrides, pause, preview scale and other field settings can change this. `vm.luau:31–46` and `luau_runtime.cpp:1438,1868` distinguish field yields from authored waits. `lib/effect/timing.luau:8–14` accumulates elapsed time after each field. `lib/effect/motion.luau` polls every field.

`dng_main.cpp:2075–2083`, `monster.cpp:834`, `editloop.cpp:2153` and `scene.cpp:1939` feed effect managers. `effscript.cpp:588–645` handles stop, pause and script state, then steps characters, copies and sprites. The fallback accumulator applies when ResumeOnField cannot resolve an owned instance. No evidence links it to these 254 modules in normal execution. `StepEffectSprite:557` advances position, angular velocity, scale, color and blink separately. `character.cpp:1306–1391` uses fractional motion time through `gameutil.cpp:1989`, `character_motion.cpp:236` and `model_assets.cpp:3973`. Transition blending samples discrete endpoint poses with a changing blend weight. Script API traces do not measure rendered pose cadence.

### Reproduce and interpret the data

Run `python3 tools/audit_effect_timing.py /path/to/luau` in a checkout with Python 3.10+ and Luau CLI. Use `--out` for a separate directory. The CLI is a developer dependency only.

* [Module results](timing-modules.csv) and [finish results](finish-modules.csv) list source-line references across each module. Result pairs give 30 Hz / 60 Hz completion in **authored units**. Mode 0 is free flight, 1 returns a synthetic hit count from frame 5, and 2 returns a wall intersection from frame 6. Modes also supply script values of 0, 1 or 2. Sun Rose receives a nonzero flight length. Finish probes use modes 0 and 1 in isolation.
* [Start sites](timing-sites.csv) and [finish sites](finish-sites.csv) give line, actual API call counts, distinct timestamps, first/last call and minimum native gap. The source column identifies shared helper calls. A gap of 0.5 is one native field. A gap of 1 is two fields. Changes count argument differences on selected properties, keyed by sprite index where applicable. Repeated additive offsets can move a sprite even if the arguments stay constant.
* The host simulates work vectors, a moving target, deterministic pseudo-random inputs, simple vector math, limited sprite state, a 24-unit model completion and logical collision responses. It does not run native physics, actual poses, sprite integration, dynamic ownership, script cancellation or GPU rendering. Unsupported getters return placeholders. Outputs are differential diagnostics, not a playthrough or exhaustive branch proof. Confirm on a live build with per-tick transforms and script-relative event timestamps.
