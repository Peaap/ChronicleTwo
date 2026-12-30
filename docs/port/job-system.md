# Phase 9 — background CPU work

## Scheduling contract

Use `game/src/platform/jobs.hpp` for finite, independent CPU work on immutable inputs. The default compute pool has one fewer worker than reported hardware threads, capped at seven. The submitting thread participates in ParallelFor. Set DC2_JOB_WORKERS to a single digit from 0 through 7 before launch to override the number of helpers. Zero runs inline. DC2_ASYNC_READS remains a separate switch for the loading pipeline.

* Keep borrowed data alive until completion. Declare the Job after its inputs. Its destructor waits even during unwinding. Call get() to observe failures. Replacing a Job waits for the previous job.
* Each index is assigned once on success. Index order and the calling thread are unspecified. A failed batch joins the remaining work before propagating the exception. It can leave partial results.
* Never hold locks needed by submitted work. Saturated queues execute on the submitting thread after four queued tasks per worker. Workers run nested submissions inline. A dedicated lookahead worker may submit to compute. Compute workers never wait on queued lookahead work.
* The pools start on demand. The coordinator drains before compute shuts down. Thread creation errors reduce the available worker count. Do not submit from global destructors.

## Workload selection

| Owner | Scheduling | Reason |
| --- | --- | --- |
| datapacks.cpp | ParallelFor over uncached, deduplicated decode jobs | Each decoder has its own output. Existing synchronized cache publication remains in use. |
| mg_texture.cpp | One catalog batch ahead | Catalog registration and GPU uploads stay on the owner thread. |
| model_assets.cpp | First image batch overlaps reference resolution | The worker receives immutable image sources. The caller joins before entering the texture set. |
| owned_read_worker.hpp | Existing dedicated I/O queue | File latency and cancelled tickets should not occupy compute workers. |
| Actor, animation, AI, collision and effects updates | Existing simulation thread | These paths share mutable scene state, callbacks and ordered gameplay events. Require a measured bottleneck and a snapshot or explicit read/write split before moving them. |

The current workloads require bounded fan-out and scoped completion. A native C++ implementation uses the existing Windows toolchain. Reconsider a graph scheduler such as Taskflow or enkiTS when workloads require dependencies across batches or priorities. No third-party scheduler was benchmarked here.

## Verification

Run JobPool.* and DatapacksTest.* repeatedly with zero, one, three and seven helpers. For end-to-end checks use native 60 Hz, seed 1234, a 640x360 offscreen window, skip events and capture frame 350 in town:10 and dungeon:3:1. Enable invincibility and DC2_PERF_ROSTER_STRESS=1 for the 33-kind dungeon test. KZ_TEXTURE_TRACE=1 reports prefetch counts and aggregate prefetch time. Compare the captured images and decoded counts before comparing time. The prefetch timer includes overlapping work and cannot be subtracted from frame time.
