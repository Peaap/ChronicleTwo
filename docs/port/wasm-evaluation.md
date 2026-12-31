# R13 · GeoraMod WebAssembly evaluation

**Decision** · Keep the interpreter as an opt-in development feature. The measured cost supports small event-driven mods. Before enabling community submissions, independently review the interpreter boundary, fuzz module loading, stress many simultaneous guests and set an aggregate frame budget. This is an in-process evaluation. Continue to review every module you approve.

## Reproduce the comparison

Use a provisioned [Windows WSL2 build](../../tools/pc-build/README.md), a wasm32-capable Clang with matching wasm-ld in Ubuntu and a local converted game archive. The host uses the existing LLVM-MinGW cross-toolchain. The guest compiler runs separately. The build pins [WAMR 2.4.6](https://github.com/wasm-micro-runtime/wasm-micro-runtime/releases/tag/WAMR-2.4.6) in [CMake](../../game/wasm/CMakeLists.txt). For an older disconnected dependency cache, verify the archive against that SHA-256 and extract its contents without the top folder to `~/ct-pre/ct-build-deps/sources/ct_wamr`. The Docker dependency scanner reads the same declaration.

From the game checkout in PowerShell, run the following commands in order.

```powershell
python -B tools/pc-build/build_ct_wsl.py --wamr --stage-name R13-stage --target darkchronicle --target darkchronicle_tests --jobs 6
python -B tools/pc-build/test_wasm.py --data "$env:LOCALAPPDATA/chronicletwo/data.zip"
python -B tools/pc-build/build_ct_wsl.py --stage-name R13-control-stage --target darkchronicle --target darkchronicle_tests --jobs 5
```

Pass `--clang /path/to/clang` to the test script for a non-default WSL compiler. Omit `--data` to run only synthetic events, faults and command tests. The full run prints a disposable `wasm-*` directory with logs and `results.json` under `../windows-native-build/R13-stage` and separate Home capture folders. The last build resets the shared CMake cache to OFF and leaves both staged executables available. No player profile is required. Keep test profiles separate from normal play, including when using Developer Mode.

## Host and author contract

- **R13.1** · The WSL wrapper requires a separate R13 stage for `--wamr`. The [runtime target](../../game/wasm/runtime/CMakeLists.txt) statically links the classic Windows x64 interpreter with software bounds checks. The default build has no WAMR runtime. It reports a Wasm approval as requiring an evaluation build.
- **R13.2** · [Guest loader](../../game/wasm/guest.cpp) checks the module envelope before WAMR validation. No imports, start section, named initialization exports, WASI, threads, JIT or AOT. Require a module of at most 64 KiB, one fixed 64 KiB memory and only the memory and two ABI exports. Each invocation gets 10,000 metered instructions and a 16 KiB interpreter stack. Guests share an 8 MiB WAMR allocator pool. The pool excludes host data and file buffers. The meter is per call and gives no wall-clock guarantee.
- **R13.3** · [Wasm ABI 1](../../game/include/georamod_wasm.h) uses a 288-byte exchange block. Both functions take no parameters and return an i32. The host checks the exchange offset, copies in settings, permissions, state and an event and accepts only state and one proposed command after successful dispatch. All 38 gameplay event kinds use the native adapter, plus mode begin and end. A guest trap disables that instance.
- **R13.4** · [Shared host](../../game/src/platform/native_plugins.cpp) verifies each approval and SHA-256 pin before loading the same bytes. No reward permission by default. The [native command rules](native-plugins.md) apply to both runtimes. The host checks event eligibility, item and quantity, queues grants and delivers results. Eight unsigned words per plugin ID persist to `georamod-wasm-state.json` on mode exit. This profile-wide sidecar is independent of save slots and reward transactions. A malformed document is preserved. Do not use counters for exactly-once delivery across crashes.
- **R13.5** · Both runtimes share Home → GeoraMod → Plugins, prerequisites, Mod settings, safe mode and Developer Mode reports. `DC2_DISABLE_MODS=1` bypasses both. DLLs remain fully trusted. `DC2_PLUGIN_PROFILE=1` logs cumulative successful event dispatch counts, total and peak nanoseconds on mode exit. The timing excludes module loading, result callbacks, reward application and state file writes.
- **R13.6** · [Integration harness](../../tools/pc-build/test_wasm.py) compares [the same counter](../../tools/pc-build/fixtures/wasm_baseline.c) compiled for each target. It also runs [fault and permission probes](../../tools/pc-build/fixtures/wasm_probe.c).
- **R13.7** · The standalone [SDK guide and helper](https://github.com/Peaap/GeoraMod/blob/61ed1a6/docs/wasm.md) build [Trail](../../examples/wasm/trail.c) as C11 or C++17 and print a disabled approval draft. Place `native-plugins/trail.wasm` and the matching entry in the profile's `native-plugins.json`. Set `runtime` to `"wasm"` and approve explicitly. Existing entries without a runtime still load as native. Do not put executable modules in content archives.

## Measurements on this Windows x64 development machine

The harness ran both counters in the same process, with timing enabled. Each value is the median of the run means. The short Lab samples include timer noise. These measure callback overhead for one tiny counter and cannot predict frame rate, heavy mod behavior or total loading cost.

| Workload | Native DLL | Wasm |
| --- | ---: | ---: |
| Five trials, 38,002 events per trial | 31.83 ns/event | 104.42 ns/event |
| Three 600-tick Dungeon Lab runs, 16 events per run | 125 ns/event | 1,131.25 ns/event |
| Total per median Lab run | 2.0 µs | 18.1 µs |
| Staged raster executable | 73,142,784 bytes | 73,273,344 bytes |

Each headless Lab run used Underground Channel, seed 1234, progressive-v2, native 60 Hz and interpolation off. The observer counted 13 spawns, one floor entry and two mode boundaries. A separate offscreen 300-tick recording and replay returned to Home with the original test save intact. The exported profile recorded 60 callbacks per plugin. This replay used Trail and the native baseline, so it is a functional check only.

At the 32-plugin limit, every counter completed 38,002 callbacks. In a separate trial, 31 infinite loops hit their individual budgets on mode entry while the remaining counter still received all 38,002 callbacks. This tests capacity for tiny modules. Larger workloads can still exhaust the shared pool or consume too much game-thread time.

The harness verified pin changes, dependencies, rejection of malformed, oversized, importing and start-bearing modules, memory bounds, refused growth, traps, busy-loop termination, read-only operation, deferred grants, queue saturation, cancellation, full inventory, Home settings and safe mode. A second launch reloaded counters and a damaged sidecar remained byte-identical. The 84 focused regression checks passed in both configurations with copied saves and test mods. No live campaign was used.
