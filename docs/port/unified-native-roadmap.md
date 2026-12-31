# Unified native application roadmap

**Decision — Option B for windows-native.** Players open DarkChronicle.exe and use one SDL3 window for setup, the frontend and gameplay. C++ owns the application. Kazarov renders through Vulkan, and Yoga lays out the frontend. Gameplay runs in the same process. An installer can run separately after the game exits. The existing importer can remain a helper while setup moves into the client.

**R1–R5 complete on `unified-native`. R6 is next.** The [progress log](unified-native-progress.md) records the lifecycle audit, implementation and automated acceptance results. The release milestone remains launcher parity and a tested update from a previous playtest.

## First playable milestone · Complete

Controller and mouse replays each passed A (dungeon) → Home → B (town) → Home → A in one process using disposable saves. Both cancelled and retried Load Game, matched the recorded cold-start gameplay fields and preserved the save catalog. The final review also passed 50 focused tests, close during return and scripted exit to Home.

Native Home is opt-in with `DC2_NATIVE_HOME=1` in the existing title loop. The WPF launcher and packaging remain in place. Carry physical controller and hotplug, live mouse, audio and on-screen checks into frontend verification. The R3 replay did not cover New Game, Home Quit, an invalid slot or dungeon initialization failure. Keep those cases in the release checklist along with the R9 soak.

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

Use [launcher navigation](../../tools/windows/Launcher/Launcher.xaml.cs), [pages](../../tools/windows/Launcher/Pages.cs), [profile](../../tools/windows/Launcher/Profile.cs), [pack audit](../../tools/windows/Launcher/PackAudit.cs) and [launcher checks](../../tools/windows/Launcher/Checks.cs) as the parity checklist.

[FirstRunRequireData](../../game/src/platform/firstrun.cpp) currently runs before normal window and renderer startup. Split data probing from the interactive setup flow. Keep the headless missing-data exit deterministic. A Vulkan startup failure needs a basic Windows error and reset option that works without a renderer.

The [existing updater](../../tools/windows/Launcher/Updates.cs) requires DarkChronicle.Launcher.exe and Game/darkchronicle-raster.exe. Ship an intermediate package the old updater accepts before changing the layout. Test shortcuts, process detection, managed file lists, rollback and relaunch against [playtest packaging](../../tools/windows/package-playtest.ps1). Preserve a migration path for users who skip the bridge release.

## R9 · Release gate and WPF retirement

Keep WPF available as a fallback during testing. Remove it from new packages once parity, migration and recovery pass. Keep the legacy upgrade path separately available.

- Run the [native suites and replays](backend-replay.md) in isolated profiles. Test identical saves against the same build launched cold. Compare gameplay events, timing and destination, including scripted transitions.
- Proposed soak target — 25 alternating campaign loads in one process after warm-up. No stale actors, duplicate listeners, stray audio, unexpected save writes or steadily growing live allocations. Report startup, return time, CPU and GPU memory, frame-time median and p95 against R1.
- Verify normal on-screen rendering and controller reconnects separately. Check no extra presentation or idle frontend simulation during gameplay. Confirm the Windows-native default of 60 Hz with interpolation off.
- Test safe startup after a bad pack, invalid display setting and interrupted update. Back up disposable fixtures and verify unrelated save files byte-for-byte. Never run destructive recovery tests against a live profile.

## R10–R13 · Optional extensions following the native release

1. **R10** — Versioned C ABI for trusted native plugins, with read-only events first and validated deferred commands later.
2. **R11** — Mod settings generated from schemas, dependency reports, asset previews and item comparisons.
3. **R12** — Developer mode for Dungeon Lab, replays, asset browsing, event tracing and profiling. Reuse the tested session boundary.
4. **R13** — Evaluate WAMR with the actual Windows cross-toolchain, bounded execution and restricted imports. Decide from measured results.

These extensions share the application services. No new scripting runtime is required to launch or play.
