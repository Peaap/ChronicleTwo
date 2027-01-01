# Unified native application roadmap

**Decision — Option B for windows-native.** Players open DarkChronicle.Launcher.exe and use one SDL3 window for setup, the frontend and gameplay. C++ owns the application. Kazarov renders through Vulkan, and Yoga lays out the frontend. Gameplay runs in the same process. An installer can run separately after the game exits. Setup runs in the client and can start the importer as a separate process.

**R17 is in progress on the development branch.** The [SDK audit](georamod-sdk-audit.md) covers the public interface through R16 and A7. The [progress log](unified-native-progress.md#r12--developer-mode) records earlier test conditions, release boundaries and manual hardware checks. Native plugins are opt-in. Wasm modules require explicit approval.

## First playable milestone · Complete

Controller and mouse replays each passed A (dungeon) → Home → B (town) → Home → A in one process using disposable saves. Both cancelled and retried Load Game, matched the recorded cold-start gameplay fields and preserved the save catalog. The final review also passed 50 focused tests, close during return and scripted exit to Home.

The workstation starter and packaged client enter Home automatically. Set `DC2_NATIVE_HOME=1` when running the development game executable directly.

## Lifetime boundaries

| Owner | Lifetime | Responsibilities |
| --- | --- | --- |
| Application | Launch to quit | Window, device, input connection, mixer, paths, settings, logging, update checks and save catalog |
| Content set | One validated load order | Mounts, registries, asset identities and associated caches. Rebuild only when all consumers are retired |
| Campaign session | New Game or Load to Home | Save state, world, actors, scripts, session audio, floor tracking, subscriptions and mod state |
| Mode | Town, dungeon, menu or event | Scene allocations, mode jobs, transient input and render references |

Keep one owner of frame presentation. Start by letting the existing mode loop run until it returns a typed outcome. Avoid introducing a second simulation clock or pumping a second frame loop during gameplay.

## R1–R3 · Prove session isolation

| Phase | Implementation | Acceptance |
| --- | --- | --- |
| R1 · Baseline | Trace startup, title, New Game, save load, return, window close, fatal exits and replay exits. Record who owns each global, callback and outstanding job. Capture cold A and B baselines. | A lifecycle inventory and repeatable isolated test with timings, resource counts and gameplay checks |
| R2 · Separate lifetimes | Keep process startup in the application. Introduce session requests and outcomes for return home, load failure, restart and quit. Replace the one-shot save handoff with a reusable slot selection. Treat legacy environment variables as initial launch inputs. | Two distinct requests reach the right campaign. Quitting from Home and closing during gameplay each shut down once |
| R3 · Playable Home | Add the native Home shell. Route return through normal mode exit, retire session work and clear stale input before showing Home. Wait for active save writes. Preserve unsaved-progress confirmation. | Pass A → Home → B → Home → A in one process with controller and mouse. Cancel or fail a load and successfully retry |

The implemented path spans [Run](../../game/src/main.cpp), [MainLoop](../../game/src/platform/mainloop.cpp), [title and Home selection](../../game/src/object/menu/title.cpp), [save slots](../../game/src/save_slots.cpp) and [campaign loading](../../game/src/campaign_save.cpp). Home and gameplay share the save catalog and validate filenames, roots and readiness when loading.

Keep the dungeon and title cleanup ticks, LoopExit and [RetireModeResources](../../game/src/event_background.cpp) in their existing order. Make shutdown explicit for normal session changes. Reserve process exit for application shutdown and deliberate terminal paths. Verify pending reads, arena references, display lists, voices, stale input, event listeners and autosave tracking before starting another campaign.

## R4–R8 · Replace the launcher experience

The [R4 profile audit and acceptance checks](unified-native-r4.md) cover settings, bindings, language, gameplay presets and save backups. The [R5 mod manager](unified-native-r5.md) reuses the VFS and publishes reviewed orders on restart.

| Phase | Implementation | Acceptance |
| --- | --- | --- |
| R4 · Shared services · Complete | Share the PC editor, profile storage, balance resolver and save catalog. Expose language and ZIP backup in Home. Document when changes take effect. | Existing profiles load in place. Unknown settings survive round trips. Manual saves, autosave and NG+ remain distinct |
| R5 · Content management · Complete | Native Home manages folders, ZIPs and module priority. Background validation checks manifests and assets. Conflicts and renderer uploads have separate views. Restart to apply. | Reordered overlapping packs, verified the actual winner on restart, rejected a broken pack and recovered with mods disabled |
| R6 · Native frontend | Build Home, Continue, New Game, Load, Settings, Mods, Updates, Release Notes, Credits and Quit. Keep original game styling, 1920×1080 logical layout, viewport anchoring, shared hit testing and controller focus. Preserve original title extras and campaign unlock rules. | No duplicate title prompt. Test all pages with controller only, then mouse and keyboard, at 16:9, 16:10, 21:9 and 32:9 |
| R7 · Setup and parity | Boot a small frontend using bundled assets before requiring game data. Offer import, progress, error recovery and retry. Finish graphics, gameplay, controls, language, save selection, backups and release notes. | Clean install without data, cancelled import, invalid data, successful import and existing install all reach the expected screen. Verify rebinding, hotplug and display rollback |
| R8 · Updates and migration | Move update status into application state. Preserve the in-game graphic, suppress it on active dungeon floors and allow floor selection. Apply after confirmed clean exit through a separate helper. Add a bridge release for old installers. | Update an old playtest to the native package, relaunch and verify saves, settings and packs. Interrupt installation and verify rollback. Offline launch still works |

Check [native Home](../../game/src/desktop_ui.cpp), [profiles](unified-native-r4.md), [pack management](unified-native-r5.md) and the [navigation replay](../../tools/pc-build/test_r6_home.py) when changing the frontend.

Unified startup [checks the data mount](../../game/src/platform/native_setup.cpp) and opens [setup](../../game/src/platform/setup_window.cpp) on the SDL window before Vulkan starts if needed. Headless missing-data runs exit with code 3. The legacy entry path still uses [FirstRunRequireData](../../game/src/platform/firstrun.cpp). The Windows graphics error dialog can reset the display for the next launch.

The [updater](../../tools/windows/Updater/Updates.cs) requires DarkChronicle.Launcher.exe and Game/darkchronicle-raster.exe. Keep both paths and the original signing key in future packages for players who skip the bridge. See [test instructions](../../tools/windows/PLAYTEST-RELEASES.md).

## R9 · Release gate and WPF retirement

WPF is retired. Keep the existing executable names, pinned signature checks and test-only legacy swap so an older playtest can still migrate. Repeat these gates for new candidates.

- Run the [native suites and replays](backend-replay.md) in isolated profiles. Test identical saves against the same build launched cold. Compare gameplay events, timing and destination, including scripted transitions.
- Minimum soak target — 25 alternating campaign loads in one process after warm-up. No stale actors, duplicate listeners, stray audio, unexpected save writes or steadily growing live allocations. Report startup, return time, CPU and GPU memory, frame-time median and p95 against R1.
- Verify normal on-screen rendering and controller reconnects separately. Check no extra presentation or idle frontend simulation during gameplay. Confirm the Windows-native default of 60 Hz with interpolation off.
- Test safe startup after a bad pack, invalid display setting and interrupted update. Back up disposable fixtures and verify unrelated save files byte-for-byte. Never run destructive recovery tests against a live profile.

## R10–R13 · Optional extensions following the native release

1. **R10 · Complete** — The [GeoraMod SDK v1](native-plugins.md) exposes read-only events, limited deferred supply requests, safe mode and Home diagnostics for trusted native plugins.
2. **R11 · Complete** — [GeoraMod](unified-native-r5.md) handles all mods, including the one-time legacy import, schema-based plugin settings, dependency reports, PNG previews and item comparisons.
3. **R12 · Complete** — [Developer Mode](developer-mode.md) brings Dungeon Lab, recording and replay, mounted assets, event tracing and game-thread profiling into Home.
4. **R13 · Development integration complete** — [Measured WAMR on Windows x64](wasm-evaluation.md) with restricted C/C++ modules, metered execution and no imports. Require explicit module approval and retain an interpreter-free build switch.

These extensions share the application services. No new scripting runtime is required to launch or play.

## R14 · Official gameplay mods

**Development integration complete.** [Official mods](official-mods.md) exposes 30 gameplay settings in Home. Town sprint, fishing, Spheda, photography, progression, combat, train access and restored weapons use the GeoraMod rules resolver. The host keeps movement, collision, inventory and save ownership. The game bundles the first-party manifests. Third-party folders and ZIPs use the same rule validator.

The staged Windows build passed 197 selected tests, including five copied campaign files, interrupted-write recovery, legacy settings, source conflicts, disabled sword routes, paused expeditions and independent scoop credit. The offscreen Home test exercises individual overrides, a ZIP owner and safe mode. Native 60 Hz replays covered manual, easy, automatic and fast fishing and guided Spheda. These are development checks. Distribution and a physical-controller playthrough are separate.

## R15 · GeoraMod Loader

[Native loader](georamod-loader.md) integrated on the development branch. Mods, Plugins, Assets, Mod Settings and Mod Browser share one local index. Host validation handles the same public package format for bundled and external gameplay. The browser currently works offline. A remote catalog and distribution service remain future work.

The staged Windows build passed 201 focused tests across 18 suites. Offscreen tests covered mouse reordering, controller navigation, legacy import, safe mode, dependency failures and settings persistence for native and Wasm plugins. The same 16 shipped manifests loaded from folders and Store ZIPs in their preset combinations. A separate launch verified the winning texture changed after saving a new priority order. Manual checks still include the physical controller and the visible **Apply & Restart** handoff.

## R16 · Expeditions and Party

The [party provider](official-mods.md#expeditions-and-party) uses [GeoraMod party ABI 1](https://github.com/Peaap/GeoraMod/blob/main/docs/party.md). The package supplies the coordinator, dialogue, board and companion rules. The host handles scene placement, menus, inventory transactions and save records. Existing profiles can use the bundled policy until they install a provider.

The SDK includes a package builder and a migration path for the older coordinator ZIP. Supply the model and textures locally. Registering the new ZIP preserves the previous load order in a backup. Disabling it pauses trips and keeps the saved jobs available when the provider returns.

## Audio checkpoint · A7

The regular Windows client includes [audio pack overrides](../PC.md#georamod-audio-packs-a7), scoped plugin cues and Home previews. The installed build loaded a bank sample, music and ambience from a test ZIP in an isolated dungeon replay. Physical speaker and headphone listening remain separate checks.

## R17 · Public SDK expansion

1. **Complete** — [Map existing interfaces and host dependencies](georamod-sdk-audit.md). Check shared headers, examples, event mappings and bundled packages against the public SDK.
2. **Next** — Add optional read-only queries for mode, player, bag and equipment. Demonstrate matching results from a DLL and a Wasm module after loading an existing campaign.
3. Specify per-campaign plugin data, migrations and disable/re-enable behavior. Keep profile preferences and campaign progress separate.
4. Expose selected gameplay services as validated requests. Start with inventory and equip transactions. Verify rejection, cancellation on scene exit and exactly-once results.
5. Publish versioned examples and a compatibility matrix. Run existing ABI 1 binaries unchanged alongside the new examples before declaring R17 complete.

## Proposed work after R17

| Phase | Deliverable | First acceptance check |
| --- | --- | --- |
| R18 | Item, weapon and equipment registration | Add an item with a stable ID and preserve it across a missing-pack round trip. |
| R19 | Enemy definitions and behavior | Extend an ordinary enemy variant with a new behavior and replay a seeded floor. |
| R20 | NPCs, dialogue, quests and placement | Install a second independent coordinator without adding a game-specific interaction. |
| R21 | Model and animation import | Validate a custom skeleton and play a clip in a disposable scene. |
| R22 | Dungeon generation and editing | Verify reachable entrances and exits over multiple seeds. |
| R23 | Yoga UI extensions | Register a panel with mouse, keyboard and controller navigation. |
| R24 | Effects modernization | Compare an imported effect against a timing and performance baseline. |
| R25 | Rendering and environmental lighting | Compare frame timings and captures for the same camera path. |
| R26 | Mod catalog and distribution | Index local packages with versions and dependencies. Keep offline installation available. |

Live reloading remains deferred. Apply content changes on restart.
