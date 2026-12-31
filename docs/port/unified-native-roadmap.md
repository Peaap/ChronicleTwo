# Unified native application roadmap

**Decision — Option B for windows-native.** Players open DarkChronicle.Launcher.exe and use one SDL3 window for setup, the frontend and gameplay. C++ owns the application. Kazarov renders through Vulkan, and Yoga lays out the frontend. Gameplay runs in the same process. An installer can run separately after the game exits. Setup runs in the client and can start the importer as a separate process.

**R1–R12 integrated into `windows-native`.** The [progress log](unified-native-progress.md#r12--developer-mode) records test conditions, release boundaries and manual hardware checks. Native plugins are opt-in. The current R13 Windows development build includes the interpreter with explicit per-module approval.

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

## Proposed next work · Optional gameplay rules

Keep the clean install playable and preserve existing profiles on upgrade. Use GeoraMod content for numbers and item definitions. Reserve Wasm for event-driven logic such as counting clears and requesting a reward. A movement formula does not need a callback on every tick.

1. **Town sprint pilot.** Add a typed town run bonus to the gameplay schema, validate it through the same pack scan as other definitions, then read the resolved value in `game/src/object/world/editctrl.cpp`. Keep the 80% stick threshold and camera, collision, walking and dungeon behavior in the host. The compatibility preset selects +45%. Disabling the bonus restores +0%. Verify the existing 1.225× at 90% input and 1.45× at full input in `first_person_walk_test.cpp`, plus keyboard, controller and disabled cases.
2. **Enhanced and Custom.** Inventory every preset-name check before switching. Resolve selected packs, user overrides and defaults to one typed rules snapshot after content validation and before campaign load. Preserve legacy `balance.json` values without rewriting the file on discovery. Replace direct Enhanced comparisons in `gameplay_balance.cpp`, `floor_snapshot.cpp` and `party_affinity.hpp` with specific flags. Enhanced becomes a curated selection. Custom can mix FP, ABS, fishing, Spheda, weapon and companion rules. Show the winning source for each value and reject duplicate ownership using existing precedence.
3. **Macho Sword.** Separate availability from identity. Move new acquisition and Build Up links into a content pack. Keep item 53, model resolution and older archive restoration in `platform/gamedata.cpp` available to the loader. Verify an equipped sword and one in the bag through disable, safe mode, save, reload and re-enable. Preserve stats and avoid duplicate recipes. Keep Aga's Sword (430) separate.

For each step test a clean profile, an upgraded profile and a mod-disabled profile before switching defaults. Never write resolved mod settings into campaign saves.
