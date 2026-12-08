# Phase 2 diffuse GI contracts

Phase 2 is opt-in. Preserve the current raster and AO paths when GI is off. Native 60 Hz and interpolation off are the playtest settings. GI runs before Streamline evaluation and the HUD. Phase 2 uses map-owned, non-skinned, opaque BLAS ranges. The Phase 1 shared 128 MiB BLAS budget remains. Phase 4 should charge skinned backing against that budget and reserve up to 32 MiB for it when the dynamic path is selected. Phase 2 makes no dynamic allocation reservation.

## Vulkan ABI

Add the shared C++ declarations in `tools/kazarov/include/gfx/ray_gi_types.hpp` and mirror the shader instance ABI in `tools/kazarov/src/cpp/gfx/shaders/ray_gi_instance.glsl`. Use uint64 C++ addresses and GLSL uint64_t. Supply size and offset static asserts. Scalars use std430 with 16-byte record alignment.

| Byte | C++ member | GLSL type | Meaning |
|---:|---|---|---|
| 0 | vertex_address | uint64_t | start of resident 36-byte vertices |
| 8 | index_address | uint64_t | start of the accepted uint32 index range |
| 16 | vertex_stride | uint | 36 bytes |
| 20 | texture_index | uint | bindless sampled-image slot, 0 is untextured |
| 24 | face_flags | uint | MG face flags |
| 28 | lighting_flags | uint | relevant Prog0 flags |
| 32 | color_mode | uint | 0 absent, 1 multiply, 2 add |
| 36 | sampler_index | uint | renderer sampler slot |
| 40 | texture_flags | uint | bit 0 means textured, bit 1 signals known representable RGBA albedo |
| 44 | instance_mask | uint | Phase 1 static mask 0xff |
| 48 | diffuse | vec4 | effective placement material |
| 64 | ambient | vec4 | authored ambient |
| 80 | object_color | vec4 | authored unlit or no-normal color |
| 96 | direction | vec4[3] | world-space authored directions, one per light |
| 144 | direction_color | vec4[3] | authored directional light colors |
| 192 | end | | sizeof 192 |

One record per accepted TLAS instance, in exactly the compact instance order that assigns custom IDs. Read uint32 indices at primitive index × 3. Read position at vertex offset 0, normal at 12, UV at 24, RGBA8 at 32. A range has one material. A multi-material visual becomes separate range instances even when its meshes share one resident buffer. Do not index materials by mesh handle alone. Keep the actual color binding independent from Phase 1's alpha-proof texture. Captured display lists own stable material state and conservatively reject unavailable or changed texture slots. Use Vulkan query object-to-world/world-to-object for hit transforms. Keep texture writes and slot reuse synchronized for compute reads. Classify a bounce as opaque only when source replacement is unconditional or a whole-range source-over alpha proof succeeds. Mark other TLAS instances non-opaque for diffuse traversal. The existing AO ray flag overrides that instance classification and preserves AO's original traversal.

The hit shader includes ambient × diffuse, positive directional Lambert × diffuse, object color × diffuse for unlit/no-normal, face vertex color with multiply or authored additive mode, and ordinary texture modulation in the same 128-neutral convention as Prog0. Decode the resulting authored RGB to linear for radiance. Document deviations from raster per-vertex quantization and model-space normal handling. Omit point lights, eye-dependent specular, fog and outline shading from Phase 2. Point lights need per-placement inputs beyond the Phase 2 ABI. Specular does not belong in this diffuse lobe. Use verified per-placement ambient and directional inputs when available, and disclose a scene-light fallback if exact per-part light setup is unavailable.

## G-buffer and boundary

The separate depth-tested pass is the project's final architecture. Revisit it only if a later representative GPU measurement rises above about **0.3 ms**. Keep `independentBlend` disabled. Reject a merged world MRT path, both the full estimate of 10,080 additional standard 3D variants and a lazy subset. A merge would still write all three attachments, while adding their compatible pipelines and attachment store/reload work around water and depth-of-field copies.

With prototype receiver coverage, the 1920×1080 offscreen test on the RTX 5070 measured 0.089 ms median / 0.100 ms p95 in Palm Brinks and 0.100 ms median / 0.114 ms p95 in Moon Flower Palace. Treat those figures as a floor until receiver coverage is improved. These command spans exclude tracing and compositing. Remeasure the separate pass at the end of Phase 2 in a presented 1920×1080 DLAA run. Report GI off, Phase 1 AO alone, and GI at 1 spp so the full GI cost is visible.

Final presented 1920×1080 DLAA measurements on the RTX 5070 used 360–361 canonical GPU frame timestamps per mode and the corrected receiver coverage. All six runs presented at 60 fps. Off means GI and AO are both disabled. The 1-spp column uses diffuse GI alone.

| Scene | GI and AO off, median | GI 1 spp, median | Phase 1 AO alone, median | G-buffer median / p95 | Trace / composite medians |
|---|---:|---:|---:|---:|---:|
| Palm Brinks | 1.642 ms | 2.182 ms | 2.409 ms | 0.094 / 0.103 ms | 0.168 / 0.031 ms |
| Moon Flower Palace | 1.601 ms | 1.895 ms | 2.060 ms | 0.099 / 0.114 ms | 0.032 / 0.017 ms |

Provide an isolated dynamic-rendering G-buffer pass. Keep all existing GS blend equations, pipeline blend states, target alpha policies, and shader blend outputs intact. Use world-space normal in RGBA16F, linear albedo in RGBA16F, and instance ID in R32_UINT, with UINT32_MAX as invalid. Use final scene depth read-only, with original jitter and clipping. Clear all three per frame and resolve only canonical eligible world surface coverage. Match recorded raster draws to accepted TLAS ranges using full resident handle, index range and model transform. Keep recorded winding and shader face flags. Known authored alpha materials that could discard fragments are ineligible. Exclude HUD, shadow and outline operations, water and effects. Track blended overlay coverage explicitly before claiming those pixels are untouched by a pre-HUD composite. The composite must leave invalid pixels and alpha unchanged.

The main receiver replay uses an exact hardware depth comparison. Its source-over coverage check allows four float32 epsilons at unit alpha to absorb interpolation roundoff. The expected-depth diagnostic uses the same opacity check. The whole-range opacity proof for bounce traversal remains conservative. At the Palm Brinks replay frame used for the visual check, this corrected horizontal gaps and raised valid coverage from 163,299 to 292,666 of 518,400 pixels.

Define `RayGiRasterInstance` as a CPU mesh handle, first index, index count, and column-major affine world matrix. Its span index equals the TLAS custom index. `RayGiGBuffer` exposes three renderer-owned images. `RenderRayGiGBuffer(list, boundary, instances)` returns an optional pointer to the current slot outputs. The G-buffer worker owns this API, draw matching and attachment transitions to compute-readable layouts. Do not dispatch GI here.

The depth-match debug view also compares the nearest depth from a replay of eligible receiver geometry against final scene depth. Its reverse-Z tolerance is `max(1e-6, 1e-5 * expected_depth)`. Green marks depth agreement, slate blue marks later or ineligible geometry in front, red marks receiver depth unexpectedly in front, and charcoal marks pixels outside receiver coverage. A color-only overlay can leave the depth green while excluding the pixel from GI. Use the Invalid view to check the final shading mask. Validate depth matching with actual DLAA jitter on a water scene and on a scene with depth of field. Keep the extra diagnostic replay and image off in all other views.

The final presented 1920×1080 DLAA checks used pre-DLAA scene captures to count exact diagnostic colors with jitter active. Palm Brinks with depth of field produced 1,695,786 matches and 377,814 nearer final-depth pixels. Underground Channel floor 1 with water produced 2,009,828 matches, 19,279 nearer final-depth pixels and 44,493 uncovered pixels. Both runs had zero unexplained mismatches, used synchronization validation and exited cleanly.

## Trace and frame ownership

Trace one cosine-weighted diffuse ray per valid pixel. Use a low-discrepancy sample sequence with per-pixel scrambling and frame rotation. The accumulated debug view averages 16 samples in one dispatch. The default ray distance is 48 world units. On miss, use three percent of the receiver's linearized authored ambient RGB and report zero hit distance. Default second bounce is disabled. Use RGBA16F for linear indirect radiance and R32F for hit distance. Provide isolated views for raw indirect, world normal, albedo, hashed instance ID, hit distance, invalid mask, accumulated indirect, and hit-shaded radiance usable for a raster comparison. The visual composite adds indirect × albedo × strength in linear RGB before encoding to the existing authored color space and running `EvaluateStreamline`. The default strength is 0.32.

G-buffer, radiance, hit distance, descriptor sets, and uploaded records belong to the canonical frame slot. Reuse only after its fence. Transfer-write visibility to BDA reads, TLAS build visibility to compute, color-attachment writes to sampled inputs, and indirect writes to composite/debug reads each need an explicit dependency. A conditionally enabled compute bindless variant requires integer-address features and nonuniform sampled-image indexing. Unsupported devices exit the GI path without affecting the rest of rendering.

## Work ownership

1. G-buffer worker owns `ray_gi_gbuffer.cpp`, `ray_gi_gbuffer.hpp`, and `ray_gi_gbuffer.vert/.frag`. No edits to existing graphics pipelines or GI trace files without orchestration.
2. Instance and hit-shading worker owns the instance metadata and hit shader helpers. Coordinate its concrete file set after the G-buffer worker finishes.
3. Trace and debug worker owns the trace/composite C++ module and compute shaders. The orchestrator owns initialization, feature toggles, build integration, and final wiring. Use separate file sets for parallel edits.

## Validation gate evidence

The LunarG 1.4.350.0 x64 validation layer was restored in the project dependency directory and selected with VK_LAYER_PATH. Opt-in validation now works on the Release build. Explicit runs with VK_LAYER_VALIDATE_SYNC=1 passed Palm Brinks, Moon Flower Palace, and the Morton's shop round trip without Vulkan VUID or synchronization errors after the changes to DLSS output usage, access masks, private-data features and input lifetimes. A pre-existing Streamline presentCommon diagnostic can still appear separately from Vulkan validation. No global registry change was needed.

Before the fixes, the replays reported `VUID-vkCmdClearColorImage-image-00002`, `SYNC-HAZARD-WRITE-AFTER-WRITE`, `VUID-vkCmdDraw-None-09600`, and `VUID-vkCreatePrivateDataSlot-privateData-04564`. The Morton run also reported `VUID-vkDestroyDevice-device-05137` during shutdown. The three clean baseline replays and both final jitter runs exited successfully.

The focused GPU replay suite checks attachment synchronization, invalid pixels, alpha preservation, hit-shader agreement and diffuse color transfer. A red wall bounced red light onto a neutral receiver through an intervening unproven transparent range. The live Palm Brinks preview showed warm indirect light on the lower wall and door. On the matched door region, mean absolute hit-versus-raster error was 0.367, 0.408 and 0.294 of an 8-bit code in red, green and blue. GI changed 12,236 RGB pixels in the live frame and changed zero pixels in the invalid mask or alpha channel.

The GI-off scene captures before and after DLAA at frame 625 match every RGBA pixel in the retained Phase 1 captures for Palm Brinks and Moon Flower Palace. Both comparisons cover a full 1920×1080 scene on the same scripted route. Forcing `DC2_RTGI=0` with the saved setting on also reproduced the default-off Palm Brinks scene before DLAA.
