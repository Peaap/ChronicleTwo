# Phase 5 diffuse GI contract

The Phase 4 baseline is ChronicleTwo `9cb9066c` and Kazarov `3d04657`. Phase 5 runs only with GI enabled. The startup diagnostic `DC2_RTGI_PHASE5=0` selects Phase 4 lighting, presets, and eligibility while retaining the separate Phase 4 geometry toggle. GI Off and the unsupported-device fallback skip GI before recording any extra scene motion, history, or composite. Keep the separate G-buffer, its receiver IDs, and GS blend rules.

## Lights and hit shading

- Capture the four ordered legacy point slots with each canonical Prog0 material. Each slot has a 16-byte world position and signed power plus a 16-byte authored color, in the original 128-based units. Restore model translation from the recorded world matrix when converting the raster-relative coordinates. The shader uses the committed instance to select slots and evaluates the legacy saturated squared falloff and cosine at the interpolated hit. It uses the raster world transform for the shading normal. Normalization at a zero vector contributes zero. Keep unlit/no-normal bypasses. Off-camera hit lighting may fall back to authored scene point slots when the exact per-part raster state is unavailable. Record that approximation in verification.
- The std430 instance appends four point slots at byte 208 followed by a 16-byte linear emission and tag at byte 336. Stride 352, alignment 16. Emission is a distinct term after shading and texture modulation. Keep all Phase 4 field offsets. Cap positive emitted radiance at 1.5 per channel before the existing stylization cap.
- Scene-boundary emitter records use two float4s, world position/radius and linear RGB/source class. The CPU records values from active authoritative fire, flare and placed light points and known spell effects. Honor active/time/placement state. Curate decorative lamps that use `cast_light=0` by exact authored identity. Start with Palm Brinks' `p01_e01a21` flare and the Moon Crystal's authored light context. Asset/material tags can flag an emitting mesh. For sprites use an authored small analytic emitter sphere. Do not insert particles or effect triangles into the TLAS.
- Select up to eight scene emitters by finite bounded radiance, radius and camera proximity before upload. Coalesce duplicate registrations and keep recording order as the deterministic tie-break. Drop the lowest-importance sources on overflow. Bound short spell flashes separately at the source, then apply the shared final stylization cap. Sphere hits contribute only when they precede the first committed triangle along a diffuse ray. Avoid emitter feedback through arbitrary glowing textures. Use a tagged-light diagnostic view and log active source counts.
- Copy the immutable capture at the canonical boundary. The trace slot owns its instance/header storage, emitter records, and descriptor sets until its frame fence retires. Host data is coherent and submitted after writes. Preserve the compute, acceleration structure and shader read barriers. A failed optional GI allocation must not partially composite the scene.

## Sampling and presets

Trace at the render resolution in all tiers, including under DLSS. Use cosine-weighted path sampling. Evaluate emitter burden during the two prescribed scene checks. Consider explicit light sampling only if a short comparison in an emitter-heavy case shows a clear quality or budget benefit. Otherwise retain pure sampling. Keep the second diffuse bounce off by default. An optional High-only experimental bounce may use at most one additional short ray with bounded per-channel throughput and bounded radiance. Never feed the composited image into a bounce. The HDR raw signal stays separate from the capped final contribution.

| Preset | Diffuse spp | Max distance | REBLUR temporal / fast / stabilized | Second bounce | Trace extent |
|---|---:|---:|---|---|---|
| Low | 1 | 32 | 12 / 3 / 6 | Off | Scene raster |
| Medium | 2 | 48 | 24 / 6 / 12 | Off | Scene raster |
| High | 3 | 64 | 32 / 8 / 16 | Optional, Off by default | Scene raster |

Auto quality is a separate opt-in setting and treats the selected preset as its ceiling. Consume fresh canonical GPU timings after the fence without a blocking query. A starting policy drops a step after eight samples over 14 ms and restores it after 90 samples below 10 ms. Keep NRD tied to the selected user tier when only trace cost changes. Use a fixed per-frame sample stride to avoid repeats at quality transitions. On a scene or camera cut reset counters and the GI history.

Set `KAZAROV_RTGI_SECOND_BOUNCE=1` to enable the experiment on High or use `DC2_RTGI_VIEW=second-bounce` on High to display the isolated contribution. The shader starts from the first primary triangle hit, limits reach to 12 world units and throughput to 0.25, and clamps the secondary term to 0.15 per channel. The primary hit distance still drives NRD.

## Area tuning

Use a versioned JSON object with a `default` entry and an `areas` table. Keys use stable asset names for `town:<map>` and `interior:<map>`, and authored stage and floor numbers for `dungeon:<stage>[:<floor>]` and `boss:<stage>:<floor>`. Exact area, dungeon theme, default, then selected preset and global user settings supply missing fields in that order. Each entry can set `strength`, `tint` (linear RGB multipliers), `bands`, `softness`, `max_distance`, and `cap` with the same finite bounds as global settings. The distance may shorten the preset reach. Initialize and validate from packaged/override data once and pass resolved values by ownership at the canonical boundary. Diagnostic readout reports the active rule key. The default entry preserves the user's global settings unless explicitly overridden.

## Capability, memory, and pass isolation

| Condition | Result |
|---|---|
| GI Off, or required ray query, AS, BDA, binding or format capability absent | Retain the original raster and normal DLSS path |
| NRD unavailable | Bypass the production GI pass and preserve raster |
| Lower-end compatible RTX | GI defaults Off like other devices. The user can start at Low or opt into adaptive cost |
| Individual resident or dynamic range over budget | Decline that range. Keep bounded allocations, release retired resources on the owning fence, and continue if the remaining scene is valid |
| Essential GI allocation or setup fails | Bypass the composite and reset history on recovery |
| Actual lost Vulkan device | Follow the renderer's existing device-lost handling. Exercise the GI error policy with an injected failure without replaying work on a lost device |
| DLSS Quality, Balanced or Performance | Keep protected outlined body regions and explain the receive limitation in the Display settings help |

Keep independentBlend disabled. Preserve water, DoF, and screen-copy ordering and the Phase 4 protected receiver mask. Do not admit GI on event/cutscene boundaries, active screen effects, photo mode, or subgames. Gate GI independently of the Streamline boundary so GI Off retains existing presentation. HUD and fades continue to composite in their existing order.

After the initial Strange Tree High run missed 60 FPS, Phase 5 dungeon GI limits alpha-tested static map casters to within 128 world units of the camera. Compare the closest point on a conservative world-space box and retain boxes intersecting the range. Geometry with unknown bounds remains subject to the existing validation. Omitted cutouts are absent from the GI scene. The optional legacy ray AO and Phase 4 compatibility path retain their original geometry policy.

## Implementation ownership and verification

- Start with the light worker. It owns the GPU light ABI, light capture, port tags, source diagnostic, shader point math and primary emitter hits. The orchestrator wires the shared public declarations agreed with the worker.
- After the light worker, the preset/area worker owns config, preset selection, the area loader and scene metadata. The robustness worker owns capability policy, budget and device-loss injection tests, and adaptive GPU timing. The coverage worker owns the Display help row. Assign any shared file to one owner at a time.
- The sampling worker follows the light worker and owns the optional bounded bounce and sampling decision. The orchestrator owns pass gating, final integration, and selective staging. The existing Save & Apply patch stays in the user's working tree outside Phase 5 commits.
- A fresh read-only reviewer audits synchronization, ABI, energy bounds, fallbacks, hysteresis, and pass isolation, and runs Palm Brinks with sync validation. A verifier uses the short acceptance list, one run per check with focused diagnosis only on failure. The initial timing captures covered four seconds per preset. The targeted Strange Tree High follow-up uses the requested five seconds. Use separate save profiles and preserve native 60 Hz with interpolation off. Require an actual Georama placement for the carryover check.
- For reproducible lamp captures use an isolated `--jump town:10` replay with `DC2_RTGI_REPLAY_HOUR=22` and `DC2_RTGI_REPLAY_LAMP=1`. The debug camera faces the authored `p01_e01h08-3` exterior lamp. For Georama use a disposable `--jump georama:0` replay and set `DC2_RTGI_GEORAMA_CAPTURE` to the screenshot path to capture the first successful non-river placement.
- For emitter attribution use `KAZAROV_RTGI_EMITTERS=0` in the control run. The control retains the mapped mesh emitters, legacy point-light terms, selected preset and REBLUR while disabling analytic emitter spheres.
