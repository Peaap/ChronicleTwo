# Pre-RT Vulkan resource lifetimes

The renderer records bounded image graphs in submission order. Display-list callbacks, upload commands and draw commands remain separate ordering boundaries. The startup wait stays enabled.

| Resource | Owner and reuse rule |
| --- | --- |
| Resident meshes and textures | Persistent allocator pools. A freed block leaves a vacant index so other live allocations keep valid block numbers. The first block of each pool stays warm. |
| Uploads | The active frame owns mapped staging spans. Small uploads start with a 4 MiB chunk. Overflow uses 32 MiB or larger chunks. A completed frame returns up to two small and one standard chunk to the global ready list. |
| Draw data | Vertices, indices and constants share aligned spans in 8 MiB chunks. The ready list keeps up to eight standard chunks and their associated descriptor sets. |
| Water, depth of field and other named targets | Names retain exclusive handles until destruction or replacement. Deferred retirement detaches old descriptors before storage can be checked out by another target. The cache matches extent, mip count, format and usage. It retains at most 16 images and 64 MiB of allocation ranges for up to 120 frame serials. |
| Transfer snapshots | A frame owns the backing allocations. Within a command buffer, a graph releases a logical image after its last use. Exact matches reuse the image. Compatible aliases can share backing storage across different extents. |

The cache limits apply to idle resources. Live resources and Vulkan block capacity can exceed those numbers.

## Adding an image pass

Use `ImageGraph::Import` for externally owned images. Declare the exit state when it differs from the ordinary resting layout. Declare each image once per pass. A temporary is a single-mip, transfer-only color image. The first operation must overwrite every pixel. The graph checks the access type, and the caller must guarantee full coverage.

Only alias images from the same command buffer and matching format. The owner must be idle, the allocation large enough and aligned for the new image, and its memory type supported. Images requiring dedicated storage are excluded. Switching aliases inserts a memory dependency and discards the incoming image's contents. Destroy child handles before their owner at frame retirement.

Keep temporal history, live descriptors and scene attachments out of the scratch alias pool. Their last reads can occur outside the local graph.

## Verification

Run `GfxGpuDisplayList.GraphScratch*` with synchronization validation for alias switching, overlap copies, arena retirement and target reuse. Include `GfxGpuDepthCopy.*`, `GfxGpuMeshDc2.SlotRetirement*`, `ScreenEffect.*`, `Water.*` and `MglibPresent.SceneMotion*` for consumers. Rebuild the standalone startup tester after changing the renderer's internal layouts. Replays within a single device lifetime do not measure the failure rate across cold starts.
