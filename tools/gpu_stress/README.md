# Offscreen startup stress tester

Run from the ChronicleTwo-source root on the Windows workstation.
The executable has a separate entry point and uses the existing Windows runtime
DLLs beside it. It does not open the game, load a profile, or mount game data.
This diagnostic build uses NVIDIA NVX image-address support.

## Build

After a normal WSL2 Windows-native build, run this from PowerShell.

    .\tools\gpu_stress\build.ps1

The script reuses the WSL Ninja commands and already built objects. It builds
private copies of the renderer, allocator and resource code under ~/ct-pre/gpu-stress.
The diagnostics patch applies there only. Rebuild the regular target first after
source changes. The standalone exe goes to ../windows-native-build/ct_gpu_stress.exe.
Its default policy uses original sampled texture clears. The runner sets
CT_STRESS_NEW only for --new. BeginFrame/EndFrame submit offscreen frames
without the main game's canonical startup wait. The tester still waits for
normal frame-slot retirement and a final readback.

## Comparing initialization policies

Use a unique batch name for each run. Both commands use the same allocator and bypass the offscreen startup guard. The only intended change is how sampled textures are initialized.

```powershell
$id = Get-Date -Format yyyyMMdd-HHmmss
python tools/gpu_stress/run.py "original-$id" --devices 10 --launches 10 --iterations 1 --continue-loss
python tools/gpu_stress/run.py "candidate-$id" --new --devices 10 --launches 10 --iterations 1 --continue-loss
python tools/gpu_stress/summarize.py "original-$id" "candidate-$id"
```

On the RTX 5070 with driver 621.40, each policy completed 100 device starts and 500 draw submissions with zero device losses. The original policy also passed, so this comparison cannot isolate the cause of the historical fault. Keep the regular startup guard. A single device with many replay iterations exercises allocator reuse but counts as one startup.

## Replay

Each batch requires a new name. The default stops on the first loss or invalid run.
A nonzero exit means inspect the run folder. Do not count a timeout as a GPU loss.

    python tools/gpu_stress/run.py old-check --launches 150
    python tools/gpu_stress/compare.py ../windows-native-build/fault-runs/startup-ab/0080-open ../windows-native-build/fault-runs/stress-control/0105

Replace the last path with the actual failed replay for a new comparison.
Compare checks the ordered initial image offsets/sizes/formats, texture slots,
copy offsets and extents, reported address, first owner, reached markers and loss site.
An address change can fail that strict check even for a related fault.
Only after a matching control, exercise the candidate.

    python tools/gpu_stress/run.py candidate-val --new --validate
    python tools/gpu_stress/run.py candidate-check --new --launches 105
    python tools/gpu_stress/run.py candidate-reuse --new --iterations 1000

--launches starts fresh processes and reuses a pipeline cache within the batch.
--iterations repeats allocations and draws on one device. It does not repeat
device startup. Detailed GPU markers and resource history cover the first six
submissions of the last device only. Never assign a late loop loss to an early texture without
additional evidence. Results live under ../windows-native-build/fault-runs/BATCH.
The runner uses the bundled fault-owner.py for loss reports.

## Device and allocation isolation

--devices 10 tears down and recreates the renderer ten times in the same
process, keeping the window system alive. Probe counters reset at each
device. A loss ends that process early. --continue-loss proceeds with the
next process, preserving a nonzero exit for the batch. The summary counts
actual device starts. Cycles within a process can be correlated.

    python tools/gpu_stress/run.py isolate --devices 10 --launches 15 --allocation paired --continue-loss
    python tools/gpu_stress/run.py alignment --devices 10 --launches 15 --allocation compare --continue-loss
    python tools/gpu_stress/run.py pages --devices 10 --launches 15 --allocation pages --continue-loss
    python tools/gpu_stress/run.py separate --devices 10 --launches 12 --allocation split --continue-loss
    python tools/gpu_stress/summarize.py isolate alignment pages separate

Each launch round rotates the order of the following arms.

* paired compares original clears at default allocation against dedicated startup images.
* compare uses default, 64 KiB aligned pooled images with original clears, and new initialization at default allocation.
* pages compares default against 4 KiB aligned pooled images with original clears.
* split compares default against separate allocations with and without
  VkMemoryDedicatedAllocateInfo. Device-required dedicated allocations
  always retain that structure. All three arms use original clears.

Alignment is a lower bound on the bind offset alignment. The device's own
requirements still apply. Allocation probes target sampled startup RGBA8
images without color attachment usage. The summary checks actual allocation
counts and offsets for the bundled fixture. It assumes its slot sequence.

## Trace scope

startup.trace comes from startup-ab/0080-open. Export another compatible lab
recording using the following command (PowerShell).

    python tools/gpu_stress/capture.py ../windows-native-build/fault-runs/startup-ab/0080-open | Set-Content -Encoding ascii replay.trace

Pass --replay replay.trace to the runner. This is a resource workload fixture,
not an arbitrary Vulkan command-stream reader. It covers five draw submissions
after the renderer's own first upload. Each line has phase, action, handle,
width, height, name. Draw rows store the number of 2D draws in width.
The exporter assumes this scene's RGBA8, single-level textures, infers targets
from depth allocation, and schedules the nine observed slot retirements at
the first submission. It uses substitutes for asset pixels, quads and pass
boundaries. The late copy recorded during frame 4 runs before the next draw.
Do not infer the exact faulting command from an address alone. Memory can be reused.
