# R13 · GeoraMod WebAssembly on Windows

**Decision** · Include the interpreter in the regular Windows development build. Code execution still requires an explicit enabled entry and matching SHA-256. Only use modules from sources you trust. This implementation runs in-process and has had an internal review. Keep automatic installation of executable mods out of scope.

## Reproduce the comparison

Use a provisioned [Windows WSL2 build](../../tools/pc-build/README.md), a wasm32-capable Clang with matching wasm-ld in Ubuntu and a local converted game archive. The host uses the existing LLVM-MinGW cross-toolchain. The guest compiler runs separately. The build pins [WAMR 2.4.6](https://github.com/wasm-micro-runtime/wasm-micro-runtime/releases/tag/WAMR-2.4.6) in [CMake](../../game/wasm/CMakeLists.txt). For an older disconnected dependency cache, verify the archive against that SHA-256 and extract its contents without the top folder to `~/ct-pre/ct-build-deps/sources/ct_wamr`. The Docker dependency scanner reads the same declaration.

From the game checkout in PowerShell, run the following commands in order.

```powershell
python -B tools/pc-build/build_ct_wsl.py --stage-name R13-stage --target darkchronicle --target darkchronicle_tests --jobs 6
python -B tools/pc-build/test_wasm.py --data "$env:LOCALAPPDATA/chronicletwo/data.zip"
python -B tools/pc-build/test_wasm_campaign.py --seed 1307
```

Pass `--clang /path/to/clang` to the test script for a non-default WSL compiler. Omit `--data` to run only synthetic events, faults and command tests. The full run prints a disposable `wasm-*` directory with logs and `results.json` under `../windows-native-build/R13-stage` and separate Home capture folders. For an interpreter-free comparison, build a separate `--stage-name R13-control-stage` with `--no-wamr`. The next regular WSL build restores the ON setting. No player profile is required. Keep test profiles separate from normal play, including when using Developer Mode.

## Host and author contract

- **R13.1** · `CT_GEORAMOD_WASM` defaults to ON. The [runtime target](../../game/wasm/runtime/CMakeLists.txt) statically links the classic Windows x64 interpreter with software bounds checks. An interpreter-free build reports `Wasm support not built` and continues loading native plugins.
- **R13.2** · [Guest loader](../../game/wasm/guest.cpp) checks the module envelope before WAMR validation. No imports, start section, named initialization exports, WASI, threads, JIT or AOT. Require a module of at most 64 KiB, one fixed 64 KiB memory and only the memory and two ABI exports. Each invocation gets at most 10,000 metered instructions and a 16 KiB interpreter stack. Guests share an 8 MiB WAMR allocator pool. The pool excludes host data and file buffers. The host splits 512,000 metered instructions per tick across the successfully initialized guests. It charges event and result callbacks against the same share. Mode entry gets a fresh allowance. These are instruction counts, with no wall-clock guarantee.
- **R13.3** · [Wasm ABI 1](../../game/include/georamod_wasm.h) uses a 288-byte exchange block. Both functions take no parameters and return an i32. The host checks the exchange offset, copies in settings, permissions, state and an event and accepts only state and one proposed command after successful dispatch. All 38 gameplay event kinds use the native adapter, plus mode begin and end. A guest trap disables that instance.
- **R13.4** · [Shared host](../../game/src/platform/native_plugins.cpp) verifies each approval and SHA-256 pin before loading the same bytes. No reward permission by default. The [native command rules](native-plugins.md) apply to both runtimes. The host checks event eligibility, item and quantity, queues grants and delivers results. Eight unsigned words per plugin ID persist to `georamod-wasm-state.json` on mode exit. This profile-wide sidecar is independent of save slots and reward transactions. A malformed document is preserved. Do not use counters for exactly-once delivery across crashes.
- **R13.5** · Both runtimes share Home → GeoraMod → Plugins, prerequisites, Mod settings, safe mode and Developer Mode reports. `DC2_DISABLE_MODS=1` bypasses both. `DC2_DISABLE_WASM=1` skips only Wasm. DLLs remain fully trusted. `DC2_PLUGIN_PROFILE=1` logs cumulative successful event dispatch counts, total and peak nanoseconds on mode exit. The timing excludes module loading, result callbacks, reward application and state file writes.
- **R13.6** · [Integration harness](../../tools/pc-build/test_wasm.py) compares [the same counter](../../tools/pc-build/fixtures/wasm_baseline.c) compiled for each target. It also runs [fault and permission probes](../../tools/pc-build/fixtures/wasm_probe.c).
- **R13.7** · The standalone [SDK guide and helper](https://github.com/Peaap/GeoraMod/blob/main/docs/wasm.md) build [Trail](../../examples/wasm/trail.c) as C11 or C++17 and print a disabled approval draft. Place `native-plugins/trail.wasm` and the matching entry in the profile's `native-plugins.json`. Set `runtime` to `"wasm"` and approve explicitly. Existing entries without a runtime still load as native. Do not put executable modules in content archives.

## Original evaluation measurements before the per-tick cap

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

## Regular build review and verification

The review covered local approvals, module loading, permission checks, state ownership, failure isolation and CPU limits. [Upstream release metadata](https://github.com/wasm-micro-runtime/wasm-micro-runtime/releases/tag/WAMR-2.4.6) and the [17 published advisories reviewed](https://github.com/wasm-micro-runtime/wasm-micro-runtime/security/advisories) showed no listed affected range including the pinned version at review time. Recheck before publishing. This is an internal development review. An independent assessment and coverage-guided fuzzing of the interpreter itself remain outside these results.

| Boundary | Control | Remaining limitation |
| --- | --- | --- |
| Local approval | Explicit config and digest of the bytes used for loading. Ignore unlisted files. Reject linked config, plugin files and state sidecars. | Anyone who controls the entire local profile can replace approvals. A hash identifies bytes and says nothing about authorship. |
| Host access | No guest imports. The host copies values, validates the proposed command, then queues a permitted grant. | A permitted grant changes inventory. Native plugins retain process privileges. |
| Resource use | At 32 guests the per-tick share is 16,000 instructions each. A guest exceeding its share stops until restart. The pinned classic interpreter mirrors the remaining count into its existing execution environment in a generated source copy. CMake checks the source hash before applying that change. | Unused shares are never transferred. Large simultaneous event bursts may stop a mod. Instruction metering does not cover validation, I/O or native plugin work. |
| Persistence | Compare with the last read before each atomic replacement. Bounded retries on mode exit wait 2, 8, 24 and 50 ms. Refuse a changed document. | The comparison and replacement are separate operations. Avoid simultaneous writers. After persistent failure check the game log. The sidecar and game save are separate commits. |

### Functional fuzzing and heavier loads

Run [the campaign harness](../../tools/pc-build/test_wasm_campaign.py) once for each seed 424242, 1307, 1, 4294967295, 10057, 711 and 21107. It compiles the same [activity histogram](../../tools/pc-build/fixtures/wasm_campaign.c) four ways using C and C++ and varies valid profiles, settings, initial state words, gameplay events and burst sizes. It checks loaded settings and all persisted words against a separate host calculation at mode exit. The inputs exercise the gameplay contract with known modules. The full integration harness separately checks a fixed corpus of rejected inputs.

Seven runs passed 112 profiles, 427 host starts, 2,107 simulated mode intervals, 126,420 ticks and 1,329,782 generated events. The table reports the median of seven per-run percentiles for normal workloads. Each row used 3,600 ticks per run. Times cover dispatch only. The final column is the slowest individual sample across runs.

| Guests | Max events per tick | Median | p95 | p99 | Maximum |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 48 | 0.115 ms | 0.221 ms | 0.301 ms | 1.586 ms |
| 8 | 24 | 0.179 ms | 0.330 ms | 0.433 ms | 1.101 ms |
| 32 | 12 | 0.246 ms | 0.469 ms | 0.683 ms | 4.590 ms |

An additional case exhausted one guest's tick share while the other 31 completed their work. An early run of seed 424242 recorded a failed state write on mode 11. The exact original OS cause was unavailable. With the retry change, the seed passed and a deliberate temporary reader lock recovered in all seven runs. External edits survived all seven checks.

The regular configuration passed 85 focused tests, including five copied saves, and the interpreter-free control passed all 84 applicable checks. A 600-tick Underground Channel Lab run with 32 heatmap guests delivered 16 callbacks each and measured 0.683 ms total across the run. A separate 300-tick replay passed. Home recognized an approved module using the staged regular executable and a disposable profile. These results do not establish a bound on frame time during full gameplay.
