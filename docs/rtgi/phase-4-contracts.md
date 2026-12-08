# Phase 4 scene geometry for diffuse GI

Phase 4 extends the canonical GI path and keeps the Phase 3 receiver G-buffer, REBLUR, and composite. GI Off takes the existing path. The startup environment diagnostic `DC2_RTGI_DYNAMIC=0` selects Phase 3 geometry while keeping GI enabled. The existing GS blend states and `independentBlend` stay as they are.

## Cast and receive

| Class | Casting geometry | Receiving coverage | Visibility mask |
|---|---|---|---|
| Map | Existing visibility-independent snapshot and resident ranges | Existing raster receiver IDs | 0x03, legacy AO plus diffuse |
| Actor | Explicitly scoped opaque body draws. Includes posed skin and rigid head, clothes and equipment under the actor model. | Existing high-bit actor receiver IDs. Use posed normals where a palette is present. | 0x02, diffuse |
| Placed | Actual canonical Georama placement draws, with recorded transforms and material. | Opaque static-depth coverage at the recorded placement. | 0x02, diffuse |
| Spawned | Explicitly marked opaque body or model fragments. Membership follows active rendering and lifetime. | Eligible actor bodies use the actor receiver path. Fragment overlays stay excluded. | 0x02, diffuse |
| Cutout | Stable texture, representable alpha-test material and verified vertex-alpha inputs. Non-opaque triangle candidates are tested in the ray query. | Only when the separate raster pass establishes safe coverage. | 0x02, diffuse |
| Morph | Current CPU-deformed visual geometry from the canonical draw, unless the object already has an explicit actor or placement class. | An eligible actor retains the high-bit receiver path. Other morphs have no dedicated receiver replay. | 0x02, diffuse |

Effects, particles, shifted outline geometry, water, and UI never register as Phase 4 casters. Do not classify by shader type alone. Each non-map collector uses an explicit source or scope. Material/depth/target checks still apply inside that scope. Map-owned cutouts stay in the snapshot even outside the camera. Visibility and lifetime of Georama and spawn casters follow their canonical object records. A removed object disappears from the next TLAS. Actor receiver IDs still use the high bit in the existing R32_UINT texture. The separate TLAS record uses its own compact custom index and caster class. Per-object IDs never participate in NRD history matching.

Phase 4 requires a map snapshot at the canonical scene boundary. On boundaries without a snapshot, skip the trace rather than inferring map geometry from arbitrary draws. GI Off and the Phase 3 diagnostic keep their legacy AO fallback.

For bounce attribution, `KZ_RTGI_ACTOR_CASTERS=0` puts the Actor class on diagnostic mask `0x04`, outside both ray queries. It keeps receiver coverage, builds, and all other caster classes intact.

## Dynamic geometry and ownership

- A skinned logical source vertex uses two 36-byte slots. Keep the original slot layout for rasterization. The compute output is a compact 36-byte ray vertex with float3 position at byte 0, float3 normal at byte 12, float2 UV at byte 24 and packed RGBA8 at byte 32. Use the current recorded palette of 32 row-major float3x4 bones. Match raster weight and bone-index clamping and its fourth influence normal convention.
- The ray material points to the compact vertex stream and uint32 index range. The TLAS instance uses the recorded local-to-world transform. Hit shading consumes the compact stream directly and retains the ambient and directional approximation. CPU-morphed immediate draws use their recorded current vertices. Only explicitly tagged draws and model frames admitted by the canonical map snapshot may submit this geometry. Preserve per-draw geometry when a mesh handle is rewritten later. A changed index topology or unrecognized source version forces rebuild or conservative exclusion.
- Use four canonical frame slots. The dynamic module owns per-slot compact buffers, copied palette and immediate input, aligned scratch, and BLAS cache. A slot fence retires all prior uses before it is reused or evicted. The dynamic backing sub-budget is 32 MiB total, 8 MiB per slot, inside the existing 128 MiB BLAS cap. Keep at most 96 MiB for resident backing while Phase 4 geometry is selected. Each slot budgets 16 MiB for vertex and pose data and up to 8 MiB for its active scratch buffer. Replaced scratch buffers remain live through the slot fence and are reported separately from BLAS backing. Report actual allocations and cap drops.
- Build dynamic BLAS with ALLOW_UPDATE. Update on matching topology and source layout. Rebuild after 32 slot-local refits by default or a changed topology. Override the refit limit with `KZ_RTGI_REFIT_LIMIT`. Zero rebuilds every time. Keep 256 dynamic ranges per canonical frame and 128 spawned range candidates. Drop the oldest short-lived candidates on overflow. Refusing a range because of the cache budget leaves the rest of GI running. The shared Vulkan allocator still treats device memory exhaustion as fatal.
- Fill a pooled instance array and keep receiver/material ordering explicit. Reuse static BLAS handles for rigid placements. Per-slot TLAS can update at equal instance count and use a build on count or storage changes. Retire resources with the owning slot or with deferred destruction. Barrier compute writes to AS build reads and hit-shader reads. Barrier BLAS writes to TLAS build reads, and TLAS writes to ray-query reads. Serialize scratch reuse.

## Alpha-tested traversal and outlines

Keep opaque geometry on hardware's opaque path. Diffuse ray queries confirm supported non-opaque triangle candidates after checking the declared material, saved texture generation and GS alpha comparison. Preserve the floor-to-integer vertex-alpha stage, texture alpha composition, and GS fragment comparison using `int(alpha * 128 + 0.5)` for representable inputs. Start with ordinary RGBA and stable known alpha. Exclude unsupported palette, AEM or reflection modes rather than making their holes solid. Hardware query candidates replace a separate ray tracing pipeline any-hit shader. Legacy AO keeps its map mask so it cannot force cutout or actor triangles opaque.

Cutout rays use level-zero texels and the bound wrap and base filter. Diffuse rays have no raster UV derivatives, so mipmapped or anisotropically filtered raster edges can differ. This is an alpha sampling approximation. Timing tiers include candidate traversal. An isolated alpha-test overhead measurement is outside the short replay budget.

Rigid head or equipment draws under the explicit actor scope may restore opaque receiver coverage alongside skinned body draws. Replay later overlapping nonreceivers in order and protect the shifted outline copies. Scaled DLSS currently uses a native-size outline source, nearest depth transfer and filtered body compositing into a smaller scene target. The protection fallback retains the Phase 3 exclusion for mismatched outline regions until native body alpha and depth can be kept per source region and verified for every filtered tap. Other scene GI remains active. Compare exact RGB on the pre-Streamline protected pixels and review presented output separately.

## Ownership

The skinning worker owns the new `ray_gi_dynamic.*` module and skinning shader. The placement/spawn worker owns explicit port tags and object lifecycle hooks. The cutout worker owns game map alpha registration, ray material alpha encoding and shader candidate confirmation. The coverage worker owns G-buffer and object-motion actor coverage. The morph worker owns tags/snapshot handoff at native model/morph and visual submission, coordinated with any map collection edits to that file. The orchestrator owns shared public fields, configuration, ray scene assembly, timing and debug ID integration across worker interfaces.

Use the short acceptance replay list from the brief. Log actor receiver coverage and slot memory, keep the posed-normal and reprojection diagnostics, and expose caster class and skin pose checks. Preserve Phase 3 GI Off output.
