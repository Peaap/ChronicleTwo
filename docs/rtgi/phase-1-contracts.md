# Phase 1 Vulkan AO contracts

## Geometry submission

`CMap::PlacePartsEnd` queues fixed map batches after scene load. The active map supplies its current opaque geometry through `CMap::CollectRayGeometry`. Use the map-owned placement table, including placements outside the raster view. Honor authored visibility, schedules, and explicitly disabled parts. Exclude camera visibility and camera-only group state from ray membership. The placement snapshot belongs to its display list, which pins the registered mesh handles. Replacing one map's snapshot drops its previous placements and keeps the other maps collected in the frame. Map unload retires batches when their last map owner releases them. A retained display list can keep those meshes and BLASes alive until the list retires.

`RaySceneRange` carries a uint32 first index and index count in elements. `RaySceneMesh` carries a generation-tagged `MeshHandle`, the same range, a texture handle used for classification when alpha testing can discard fragments, and 16 column-major object-to-world floats. These are CPU records. Vulkan consumes a 3×4 row-major affine transform in the standard 64-byte `VkAccelerationStructureInstanceKHR`; its custom index is the slot in the submitted instance array and its mask is `0xff` in Phase 1. Vulkan uses an index buffer of uint32 elements and a vertex stride of 36 bytes. Position is three float32 values at byte zero. Strip and fan inputs must reach Vulkan as triangle lists.

A fixed batch can contain several ranges with different render states. Preserve range-level inclusion. Retain local-space BLAS records for resident eligible ranges and use the resident buffer addresses. Prepare eligible ranges during upload when the map already tagged the batch. Build a previously resident range lazily if it had never been tagged for upload preparation. Exclude skinned and morphing geometry, water, effects, UI, shadow geometry, and cutout surfaces that need alpha intersection logic. Scenes with no designated world geometry snapshot may keep the pre-existing raster AO fallback. A snapshot with zero eligible instances must skip AO.

## Vulkan ownership and limits

The device thread owns BLAS cache changes. Uploads precede draw submission on the same queue. Synchronize vertex and index writes with AS build reads, scratch reuse, BLAS writes with TLAS reads, and TLAS writes with compute ray queries. Per-slot scratch, instances, TLAS, depth copy, and descriptor updates must wait for the slot fence. A recorded or submitted display list holds its referenced mesh resources until retirement. Mesh release or vertex update invalidates the BLAS cache entry. Actual AS and backing buffer destruction is deferred past earlier submissions. A new mesh generation cannot inherit AS records from an old one.

The resident BLAS storage budget is 128 MiB and includes deferred BLAS allocations until GPU-safe destruction. A budget miss may disable AO for that frame to avoid partial occlusion. Report TLAS and scratch independently. Measure compaction against actual resident sizes before adding it. Preserve unsupported-device fallback and existing renderer device-loss behavior. Verify teardown and fresh renderer initialization with an actual run where available.

## File ownership

- World and visual worker owns `game/src/object/world/map.cpp`, `game/include/map.hpp`, the existing arena teardown hook in `game/src/object/event/scene.cpp`, `game/src/render/mg_visual.cpp`, `game/include/render/visual_mesh.hpp`, and focused tests in `game/src/tests/mg_visual_test.cpp`.
- Backend worker owns `tools/kazarov/include/gfx/{gfx,displaylist,ray_shadows}.hpp`, `tools/kazarov/src/cpp/gfx/{displaylist,ray_shadows,resources,renderer}.cpp`, and focused tests in `tools/kazarov/src/cpp/tests/gfx_displaylist_test.cpp`. Coordinate any interface adjustment with the orchestrator before changing declarations.
- The orchestrator owns this contract and integration. Review and verification are read-only except for out-of-tree logs and captures.

## Acceptance

Build and run focused tests. With native 60 Hz and interpolation off, compare Palm Brinks and Moon Flower Palace before and after camera rotation. Capture screenshots, record selected ray instances and raster draw counts across the sweep, check that static BLASes are reused after warming, and measure BLAS and TLAS storage and build timing. Check level transitions and ordinary shutdown. Record the exact Vulkan device and render resolution and disclose whether sync validation and device loss were directly exercised. Log zero eligible instances and budget failures explicitly.
