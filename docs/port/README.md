# Windows engineering guide

Start with the [Windows checkout and build guide](../../tools/pc-build/README.md). The [project overview](../../README.md#repositories) explains which repository owns each part. Run tests with a disposable profile and separate game data.

## Current guides

| Task | Read first | Related references |
| --- | --- | --- |
| Work on Home | [Unified roadmap](unified-native-roadmap.md) | [Profiles and settings](unified-native-r4.md) · [PC controls](../PC.md) · [Save recovery](save-recovery.md) |
| Change gameplay | [Backend roadmap](backend-roadmap.md) | [World and scene lifetime](world-session.md) · [Actors](actor-management.md) · [Animation](animation-system.md) · [Collision](physics-collision.md) · [Events](gameplay-events.md) |
| Manage content | [GeoraMod in Home](unified-native-r5.md) | [Asset conversion](../PORT_ASSET_MIGRATION.md) · [ZIP format](../PORT_ARCHIVE_FORMAT.md) · [Asset database](asset-database.md) · [Definitions](gameplay-definitions.md) · [Weapon registry](weapon-registry.md) · [Content API](native-modules.md) · [Native ABI](native-plugins.md) · [Wasm evaluation](wasm-evaluation.md) |
| Debug a frame | [Developer Mode](developer-mode.md) | [Jobs](job-system.md) · [Scene memory](scene-memory.md) · [Vulkan resource lifetimes](raster-resource-lifetimes.md) |
| Reproduce a bug | [Dungeon Lab](dungeon-lab.md) | [Headless replays](headless-replays.md) · [Backend replay](backend-replay.md) · [Crash reports](../CRASH_REPORTS.md) |
| Verify a build | [Local validation](../../tools/pc-build/README.md#local-validation) | [Release and manual CI](../../.github/workflows/private-ci.yml) · [Windows workflow](../../.github/workflows/windows.yml) · [Release procedure](../../tools/windows/PLAYTEST-RELEASES.md) · [Changelog](../../CHANGELOG.md) |

Use `validate.bat --plan` to preview affected tests locally. Reserve hosted CI for releases and manual runs. The Windows workflow cross-compiles x64 executables on Ubuntu, audits and packages the runtime, then runs non-GPU CTest cases and Rust tests on Windows. A successful run does not cover the GPU, retail data or physical controllers. Use [native 60 Hz verification](native60-verification.md) and the relevant replay for those changes.

## Historical records

These documents preserve decisions and measurements at the time they were made. Their branch names, setup commands and menu labels can differ from the current guides above.

- [Gameplay milestones](../GAMEPLAY_ROADMAP.md) and the [crash reporting plan](../LOGGING_CRASH_PLAN.md) describe earlier designs. Check [published playtests](../../CHANGELOG.md#published-playtests) for availability.
- [Unified milestone evidence](unified-native-progress.md) records the transition from WPF to native Home and the later GeoraMod work.
- [Original data layout](../DATA_LAYOUT.md), [initial port plan](../PC_PORT_PLAN.md), [port handoff](HANDOFF.md), [wave reports and schedules](process/), [record layout](records.md) and [build measurements](buildperf.md) cover the original port.
- [Native sequences](sequences.md) covers the current script runner, .flow compiler and validation.
- [Luau plan](luau-plan.md) and [migration handoff](luau-handoff.md) explain how the game's own scripts were converted. GeoraMod uses the interfaces above.
- The Windows renderer uses Vulkan rasterization. Scene motion and Streamline support DLSS before HUD compositing. Historical lighting experiments remain in the archive tags below.

## Archive tags

Use [game tags](https://github.com/Peaap/ChronicleTwo/tags) and [engine tags](https://github.com/Peaap/Kazarov/tags) for historical comparisons. Both repositories develop on `windows-native`.

| Snapshot | ChronicleTwo | Kazarov |
| --- | --- | --- |
| Original baseline | `archive/master` | `archive/main` |
| Retired PC branch | `archive/pc-port` | `archive/pc-port` |
| Early PC work | `archive/pc-port-wip-2026-12-08` | `archive/pc-port-wip-2026-12-08` |
| Rendering experiments | `archive/rtgi-phase2-local` through `archive/rtgi-phase5-local` | Same tag names |

For a local comparison, fetch the desired tag from your fork and use `git diff archive/pc-port..HEAD --stat`. To reproduce a historical game checkout, use the submodule commit recorded by that checkout. Matching tag names alone do not guarantee a matching engine.
