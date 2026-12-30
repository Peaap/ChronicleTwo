# Unified native progress

## R1 baseline

Done when there is **a lifecycle inventory and repeatable isolated test with timings, resource counts and gameplay checks**.

| Item | Done when | Evidence |
| --- | --- | --- |
| 1 | Lifecycle inventory covers startup through every exit below | DONE. WSL2 build_windows_native.ps1 -Tests completed in 8.47 s. Four focused tests passed in 91 ms. |
| 2 | Repeatable isolated cold A and B loads report timings and resource counts and pass gameplay checks | Pending |

Focused GoogleTest filter from windows-native-build

```
DataRead.ModeRetirementCancelsPendingButPreservesRetainedBytes:InputStartup.ShutdownRetiresScriptedControllerSnapshotsBeforeTheNextSession:SaveSlotTest.PendingSpawnIsDiscardedOnMapMismatchAndNewGame:SaveSlotTest.CampaignReplacementRetiresSameFloorSnapshotOnlyOnSuccess
```

### Lifecycle inventory at 5b0b82d5

Paths below are relative to game/src unless specified. These are ownership observations from source. Exit paths are not all exercised by the cold test.

| Owner | Live state and callbacks | Boundary and outstanding work |
| --- | --- | --- |
| Application, main.cpp Run | PathsConsumeArgs, g_options, LogInit, CrashInit, ConfigLoad, balance and graphics selections | Crash writer and terminate/platform/Kazarov fatal hooks live across modes. FirstRunRequireData checks the marker and archive or directory before window creation. |
| Content, platform/dataread.cpp | InitCDFile, mounts, datapacks, content and model registries | InitReadBG cancels unfinished owned_bg_slots and drops pending tasks before remount. A dropped ticket does not prove the worker idle. Keep mounted content alive through outstanding reads. |
| Application, Run and present.cpp | Window, InputInitForRun, installed script or live devices, renderer and pipeline cache, renderer progress callback, presentation state | PumpHost polls window and input. Clock drives OnVerticalBlank and ApplyConfigChange is the config hook. The existing frame path owns presentation. Headless disables the render thread. Queued frames, display lists and GPU resources need separate lifetime checks on live hardware. |
| Application, audio_init.cpp | DefaultMixer, RenderMixer device callback or RenderTicks clock hook in headless play without WAV capture | AudioShutdown removes the hook and stops output. Scene BGM, SE, streams and voices belong to gameplay even though the mixer survives mode changes. |
| Run and platform/mainloop.cpp | Optional gameplay_stats subscription and Discord worker, MainLoop stack subscriptions floorTracking and mod_events | Stats End and Discord Stop follow MainLoop return. Floor defeat and mod observers live for the entire loop. std::exit bypasses stack destruction. |
| Campaign, platform/mainloop.cpp and campaign_save.cpp | SaveData via PortActiveSaveData, MainScene.save_data, user and battle state, play time VSync callback, campaign session progress, manual source, tree flag, victory and floor_entry | InitSaveData resets campaign, mod and floor state, initializes save, clears battle fractions, pending spawn and play clock. PortSubGameSaveData occupies the title/extras arena prefix. |
| Save catalog and campaign | save_slots.cpp SaveSlots, pending spawn, import hook, floor_snapshot.cpp tracking, town layouts, arrival and floor visit state | Manual and arrival writes return synchronous results. PortAutosaveResetArrival exits tracked floor and forgets entry after mode init. PortAutosaveStep tracks control and arrival. Headless, jump and scripted launches disable normal autosave. |
| Mode, MainLoop | PortLoopNo, previous/next numbers, InitArg and NextInitArg, LoopInit/Main/Exit tables, main arena, actors, scripts, pad capture | Entry cuts interpolation, resets quick change, icons, heading and actor bindings, calls LoopInit and discards the transition menu key. mgBeginFrame and mgEndFrame bracket mode work. |

### Transition trace

1. MainLoop initializes the save, scene and pad. Title is the normal entry. Debug jumps may override it. In object/menu/title.cpp TitleInit borrows scene and menu memory, starts sound and memory card work. TitleLoop advances language, card, copyright and movie states as applicable.
2. New Game calls InitSaveData, grants starting items and opens the costume menu. On confirmation the start branch schedules dungeon map 0, floor 20, event 1010, starts play time, applies config, equipment and party. BeginPlus shares the opening with separate equipment handling.
3. Continue opens MENU_OPEN_TITLE_SAVE. ContinueLauncherSave consumes DC2_LAUNCH_SAVE once per process via static checked, scans including autosave and requires exact basename, root and Ready state. Failure stays at title. campaign::Load rereads and validates the document and dungeon session before replacing live save, gauges, towns, progress and mods. It binds the campaign and conditionally restores town spawn. MenuArg.result feeds NextLoop with town submap, dungeon floor or tree and chapter overrides.
4. NextLoop defaults to menu, redirected to title outside debug. Preserve mode-owned exit work. Developer return calls PreExitLoop for edit or runs a final dungeon/title tick. TitleExit stops effects and resets pad menu state and font. Dungeon redirect and LeaveDungeon precede LoopExit, then event_background.cpp RetireModeResources cancels reads, clears event pack and retires model assets, then FinishTrialExit. Capture ends and two pad updates straddle syncs. Returning to title resets sound ports. No reusable Home boundary exists.
5. An out-of-range next loop ends MainLoop after mode teardown. It stops SE and voices, steps sound twice and closes the game pad. Run ends presence and stats, removes PumpHost and config hook, shuts input, audio, renderer, window and log. Registered exit handlers also run on normal return. Host flags guard repeated teardown.
6. Window close and graphics restart exit from PumpHost. Lab tape failure exits 2, EOF exits 0 after optional tail. Frame caps in present.cpp exit successfully inside presentation. These skip normal loop cleanup. Registered handlers run in reverse order where installed (stats, audio, renderer, input, window, log, optional relaunch).
7. Usage and missing data exit early. Kazarov window and renderer startup failures can exit 1. crash/crash.cpp CrashReportAndExit reports and flushes then aborts or uses _Exit, bypassing normal handlers. Never depend on these paths for campaign cleanup.

Physical controller, hotplug and visual quality — NEEDS MANUAL CHECK.
