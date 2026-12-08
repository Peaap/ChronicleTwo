# Phase 3 diffuse GI contracts

Keep the Phase 2 separate depth-tested receiver pass and existing GS blend states. Phase 3 runs on canonical scene frames at render resolution. It prepares scene motion, traces diffuse rays, dispatches NRD, applies stylization in the composite, then evaluates Streamline and draws the HUD. Off bypasses Phase 3 allocations and commands and retains the original frame path.

## NRD and guides

Pin [NVIDIA NRD v4.18.0](https://github.com/NVIDIA-RTX/NRD/releases/tag/v4.18.0) and use `REBLUR_DIFFUSE`. The existing full-rate diffuse trace supplies its signal directly. NVIDIA's published 1080p library memory is 76.19 MiB for REBLUR Diffuse and 90.81 MiB for RELAX Diffuse. Use native Kazarov Vulkan dispatch and embedded SPIR-V. Build static with the port toolchain, with DXIL, DXBC and compute quad intrinsics disabled. Use the verified default `NRD_NORMAL_ENCODING=2` and `NRD_ROUGHNESS_ENCODING=1`. The signed-normal encoding exposed an upstream RELAX shader compiler error when building the whole library.

| NRD resource | Format | Source and conversion |
|---|---|---|
| IN_DIFF_RADIANCE_HITDIST | RGBA16F | Convert finite, nonnegative, receiver-albedo-free linear RGB to NRD YCoCg. Alpha is the average of per-ray normalized first hit distances. Use NVIDIA's formula with A=3, B=0.1, C=20 and roughness 1. A valid miss uses normalized 1. Preserve the Phase 2 raw distance diagnostic's zero miss sentinel. |
| IN_NORMAL_ROUGHNESS | A2B10G10R10 UNORM | Convert the signed world normal to NRD's 10:10:10 normal/roughness encoding. Roughness is a constant 1 and material ID is 0 for world or 1 for a raster-only actor. |
| IN_VIEWZ | R32F | Positive linear view Z from reverse-Z, `projection[14] / (depth - projection[10])`. Invalid receiver ID or clear depth writes a finite sentinel above the configured denoising range. |
| IN_MV | RG32F | Existing previous-minus-current motion, in render pixels, positive Y down and without jitter. Set NRD 2D motion scale to `{1/W, 1/H, 0}`. |
| OUT_DIFF_RADIANCE_HITDIST | RGBA16F | Decode YCoCg back to linear RGB before stylizing and multiplying by receiver albedo. |

Pass unjittered column-major view and projection matrices. Flip projection row Y (indices 1, 5, 9, 13) on the copies passed to NRD. Pass the negative of the renderer's current/previous raster jitter as NRD sample offsets. The reprojected-history view samples `current pixel + motion + previous raster jitter - current raster jitter`. Show current and reprojected prior diffuse signal side by side, with rejected samples identified.

## Settings and stylization

| Tier | Rays per pixel | Distance in world units | REBLUR temporal frames / fast frames / stabilized frames |
|---|---:|---:|---:|
| Off | 0 | 0 | Bypass |
| Low | 1 | 32 | 12 / 3 / 6 |
| Medium | 1 | 48 | 24 / 6 / 12 |
| High | 2 | 64 | 32 / 8 / 16 |

Full-rate sampling in all active tiers. Existing saved boolean true migrates to Medium. Settings expose strength (default 0.32, range 0–2), saturation (1, range 0–2), per-channel tint (linear RGB, default white, range 0–2), bands (3, range 2–6), soft edge (0.15, range 0–0.49 of a band), and contribution cap (0.12 linear RGB, range 0–0.5). A single brightness scale preserves hue when capping. Use authored receiver albedo once and composite only indirect in linear color. Reduce the cap on already-dark raster pixels to keep painted and vertex-lit shading readable. Show raw denoised and stylized indirect side by side.

## Coverage and outline ownership

Reserve the high bit of the existing R32_UINT instance ID for raster-only actor receivers. Skinned actor draws identified by `kProg0Skinned` and a recorded palette write `0x80000000 | actorIndex`. Allocate actor indices below `0x7fffffff` and keep `0xffffffff` invalid. The trace and composite accept these IDs as receivers, and the hit shader continues to index only the static TLAS records. Actors receive GI in Phase 3. They begin casting GI in Phase 4.

Decode IDs in this order: check `0xffffffff` first, classify by `id & 0x80000000`, then extract the local index with `id & 0x7fffffff`. Only the map branch may index the TLAS record buffer, with a bounds check. Actor paths use receiver geometry from the G-buffer and a shared ambient fallback. Camera-hit diagnostics skip actor IDs. The instance debug view distinguishes map, actor and invalid pixels. Actor indices may be per draw and change each frame. NRD or custom reprojection history must never compare actor indices across frames. Use the motion vector, depth, normal and the stable map/actor material class to reject history.

The history-rejection class is limited to map, actor and invalid. It never uses per-instance map IDs or per-draw actor indices. NRD 4.18.0 documents the encoding-2 material field in the packed normal/roughness input and the `minMaterialForDiffuse` threshold. Set the threshold to 0 so REBLUR distinguishes map material 0 from actor material 1. Invalid pixels use the out-of-range ViewZ sentinel. REBLUR's own depth, normal and motion checks continue to handle disocclusion. The debug warp uses the same coarse class to illustrate rejected history.

Derive map versus actor solely from the receiver ID high bit. An effect mask can exclude a pixel, but cannot convert a map receiver into an actor or the reverse. With material threshold zero, a class change rejects history. Use one per-frame denoising range greater than the camera's finite far plane, shared by NRD settings and guide conversion. Encode invalid ViewZ to twice that range and keep the receiver sentinel authoritative in the production composite, regardless of NRD output. Show valid receivers outside the denoising range distinctly in the guide diagnostic so the quick capture can count them.

Use the final shared depth and exact receiver test. Keep shifted outline copies and translucent overlays masked. Restore a conservative opaque actor interior by replaying the offscreen body geometry at its unshifted, opaque body copy, using the actual recorded matrix, skin palette, depth and material coverage. Leave effect-blended or unproven outline regions excluded. Use the same posed normal transform as the raster shader, and extend `DrawSceneObjectMotion()` to write valid previous-pose motion for eligible outlined actors. Account for outlined geometry's unjittered target and preserve the GI-off motion path. Check outline RGB equality on matched pre-DLAA frames, separately check for GI on the body, and verify posed normals in the normal view. Include a moving character in the short reprojected-history pan check to expose ghosting and disocclusion. The optional DLAA filter can mix neighboring scene pixels.

Outlined body replay currently requires a one-to-one mapping between the outline target and the scene raster. Native-size rendering and DLAA meet this condition. Upscaled DLSS keeps the mismatched outline regions protected, so those outlined bodies are excluded from this GI path. Offscreen nonreceiver meshes mask overlapping body coverage in their original draw order.

## Frame ownership and interfaces

- `RayGiDenoiseFrame` carries current and previous `SceneCamera`, previous/current raster jitter, motion image, the selected tier, and reset status. Kazarov's scene boundary computes it after motion generation and before the trace composite. Where the main target must be copied for Streamline, copy scene color after GI.
- `DenoiseRayGi(frame, gbuffer, depthView, rawRadiance)` consumes the slot-owned raw signal with normalized hit distance in alpha and returns the slot's encoded output image, or null if unavailable. A null result bypasses the production GI composite. Raw Phase 2 diagnostics remain available. Preserve the standalone phase 2 trace interface used by focused tests.
- The denoiser owns one instance and permanent history across canonical frames. Dispatch only on the canonical graphics queue in order, with explicit compute read/write barriers across frame boundaries. Each frame slot owns its transient pool, app guides and output, dispatch constant records and descriptor sets. Reuse after the slot fence. Resolve descriptor spaces and binding offsets from the SDK. Reuse or destroy all images and descriptors with their owning slot, and create a fresh persistent history on size changes using deferred destruction or a retired queue.
- Reset on first use, cut flags, map or scene changes, a skipped canonical GI frame, repeated source list, tier/size change, or suspended/invalid scene. Photo mode, supported subgames and Spheda omit the boundary. Set `CLEAR_AND_RESTART` on re-entry and seed previous matrices and jitter with current. Only successful canonical GI work advances history.
- The NRD worker owns `ray_gi_nrd.*`, guide shaders and vendor/build integration. The stylization worker owns trace/composite and opaque actor receiver sampling. The settings/reset worker owns the public options, port UI/config and scene motion/boundary integration. The debug worker owns reprojected history and its shader, independent of the trace compositor. Orchestrator resolves shared interfaces with the owners before merging.

## Quick verification

Use one short pass per check: focused tests, Palm and Morton's shop synchronization validation, one matched GI-off baseline, one outline/body diff, three screenshot views and one timing of 5 seconds or less per tier. Report timings separately for canonical GPU frame and NRD. Phase 4 is outside this contract.

The native Windows build linked static NRD from the local `ct-build-deps/nrd-4.18.0` dependency directory. The exported Windows dependency bundles pin DXC 1.9.2609 and the NRD, ShaderMake and MathLib source archives. The focused Windows test run passed all 60 tests in the GI, snapshot, PC options and platform configuration suites. Palm Brinks and the Morton's shop round trip loaded NRD 4.18.0, ran presented DLAA at 1920×1080 and exited with zero Vulkan validation errors or synchronization hazards. The shop retry used the same input and ended at frame 920, after the logged TLAS sequence returned from 255 shop ranges to 273 town ranges. The first launch timed out while in the shop.

At frame 625 of the Palm Brinks baseline, the GI-off images before and after DLAA are byte-identical to Phase 2. The frame-292 outline comparison preserved all 317,636 RGB pixels in the conservative protected mask and changed 1,092 of 2,404 actor receiver pixels. The full comparison changed zero alpha pixels. The moving-character reprojection capture marked zero valid pixels above the shared denoising cutoff.

The one-pass Palm Brinks timing series on the RTX 5070 used 1920×1080 DLAA, interpolation off and roughly four measured seconds per tier. All runs presented at 60 fps. Low and Medium both trace one ray per pixel. The small difference between those runs includes frame-to-frame scene variance.

| Tier | Median canonical GPU time | Median NRD time |
|---|---:|---:|
| Off | 1.452 ms | Bypass |
| Low | 3.294 ms | 1.299 ms |
| Medium | 3.244 ms | 1.243 ms |
| High | 3.421 ms | 1.291 ms |
