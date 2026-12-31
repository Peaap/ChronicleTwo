# Unified native progress

> Milestone log. Earlier entries describe the build at that milestone. See the [Windows engineering guide](README.md) for current instructions.

## R1 baseline

Done when there is **a lifecycle inventory and repeatable isolated test with timings, resource counts and gameplay checks**.

| Item | Done when | Evidence |
| --- | --- | --- |
| 1 | Lifecycle inventory covers startup through every exit below | DONE. Source audit at 5b0b82d5. Four focused tests cover read cancellation, input shutdown, pending spawn and floor snapshot ownership. |
| 2 | Repeatable isolated cold A and B loads report timings and resource counts and pass gameplay checks | DONE. WSL2 build_windows_native.ps1 -Tests completed in 62.76 s. Cold acceptance passed below. |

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

### Work that can outlive a tick

- MainLoop starts CreateGamePadThread(&GamePad__2). In input/gamepad.cpp the scheduler worker GamePadStep advances the captured pad by elapsed VSync ticks and yields. Replacing it, passing null or calling ShutdownInput stops the worker. StopControllerThread terminates and deletes it before clearing the capture and also runs at process exit before scheduler destruction. Keep host devices alive across sessions and retire the worker before releasing its pad.
- Dungeon and town own the loading screen during initialization. object/dun/dng_main.cpp:527 and object/world/editloop.cpp:611 call CreateNowLoading. When enabled, object/menu/nowload.cpp:367 starts NowLoadingLoop with static ThreadStack__3 in the thread parameters. It presents frames with mgBeginFrame and mgEndFrame while yielding to the loader. Both modes call NowLoadingBarSteEnd then DeleteNowLoading (965–966 and 948–949 respectively). Deletion waits for the end step, terminates and deletes the worker, then releases the texture block. The dungeon exits in step 7 can bypass this sequence.
- Fishing owns StepDataLoading. In object/subgame/fishing.cpp:1678–1679 it resets MotionBuff and calls CreateLoadThread, which reserves 0x40000 bytes there for the stack and creates the worker at 1357. DeleteLoadThread drains, terminates and deletes it on break (1623), load failure (1687) and success (1704). A process exit or direct return past those paths skips retirement. Drain before reusing the arena or fishing state.
- **Windows stack ownership (review 2 correction).** tools/kazarov/src/cpp/sce/eekernel_threads.cpp:275–298 ignores the supplied stack fields. StartThread creates a separate Windows fiber with a 1 MiB stack (62, 92). A second load would overwrite TheadID__3 and leave two presenters sharing progress and textures, but they would not execute on the same static stack.
- platform/owned_read_worker.hpp BackgroundReads owns a static worker and weak queued tasks. The mode holds tickets and consumes future bytes on the owner thread. Cancellation can leave a running task with owned bytes. The worker joins on destruction.
- platform/jobs.hpp owns static compute and coordinator pools. Job destruction waits on pending work, including model_assets.cpp first_batch and mg_texture.cpp next_decode. Datapack decode and shadow building use parallel batches. Pool shutdown joins the threads.
- present.cpp published holds current, previous and overlay display list references under publish_mutex plus an optional canonical image. Render consumers can hold a copy. A mode interpolation cut alone does not establish GPU completion. ShutdownRenderer releases UI art before renderer shutdown.
- Title rush video uses RushMovie (Term and SwitchThread on debug exit). video/player.cpp delegates threaded decoding to the codec. Sound playback and the mixer callback can continue beyond individual scene allocations.

### Transition trace

1. MainLoop initializes the save, scene and pad. Title is the normal entry. Debug jumps may override it. In object/menu/title.cpp TitleInit borrows scene and menu memory, starts sound and memory card work. TitleLoop advances language, card, copyright and movie states as applicable.
2. New Game calls InitSaveData, grants starting items and opens the costume menu. On confirmation the start branch schedules dungeon map 0, floor 20, event 1010, starts play time, applies config, equipment and party. BeginPlus shares the opening with separate equipment handling.
3. Continue opens MENU_OPEN_TITLE_SAVE. ContinueLauncherSave consumes DC2_LAUNCH_SAVE once per process via static checked, scans including autosave and requires exact basename, root and Ready state. Failure stays at title. campaign::Load rereads and validates the document and dungeon session before replacing live save, gauges, towns, progress and mods. It binds the campaign and conditionally restores town spawn. MenuArg.result feeds NextLoop with town submap, dungeon floor or tree and chapter overrides.
4. NextLoop defaults to menu, redirected to title outside debug. Preserve mode-owned exit work. Developer return calls PreExitLoop for edit or runs a final dungeon/title tick. TitleExit stops effects and resets pad menu state and font. Dungeon redirect and LeaveDungeon precede LoopExit, then event_background.cpp RetireModeResources cancels reads, clears event pack and retires model assets, then FinishTrialExit. Capture ends and two pad updates straddle syncs. Returning to title resets sound ports. No reusable Home boundary exists.
5. An out-of-range next loop ends MainLoop after mode teardown. It stops SE and voices, steps sound twice and closes the game pad. Run ends presence and stats, removes PumpHost and config hook, shuts input, audio, renderer, window and log. Registered exit handlers also run on normal return. Host flags guard repeated teardown.
6. Window close and graphics restart exit from PumpHost. Lab tape failure exits 2, EOF exits 0 after optional tail. Frame caps in present.cpp exit successfully inside presentation. These skip normal loop cleanup. On return or std::exit, atexit handlers run in reverse registration order. main.cpp registers relaunch, log, window, input, renderer, audio and optional stats teardown. Other registrations are the crash writer's g_exiting flag (crash/crash_report.cpp:571), Discord Stop (platform/discord_presence.cpp:114) and StopControllerThread (input/gamepad.cpp:554).
   - Kazarov registers StopRenderThread via atexit when it starts the render worker (tools/kazarov/src/cpp/gfx/thread.cpp:144). This joins the worker before static destruction.
7. Usage and missing data exit early. Kazarov window and renderer startup failures can exit 1. crash/crash.cpp CrashReportAndExit reports and flushes then aborts or uses _Exit, bypassing normal handlers. Never depend on these paths for campaign cleanup.
   - **Invalid game data registry.** If dc2::catalog::LoadCampaign fails (platform/mainloop.cpp:1785–1788), MainLoop prints the diagnostic and returns before its final sound and pad cleanup. Run still performs normal host shutdown and returns kExitOk (0) at main.cpp:712–724. R2 needs a distinct startup failure outcome so this cannot be mistaken for a clean quit.
   - **Dungeon load failure.** object/dun/dng_main.cpp:742 exits 1 if PortLoadDungeonArticleModels fails during initialization. This currently prevents a retry. Allocation failure (121), unavailable monster arena lifetime (614) and failed monster slot assignment (623) can also exit while the loading worker is live.
   - **R2 recovery requirement.** Before returning a recoverable load failure, finish the active loading bar and retire its presenter. Ensure NextProgBarWidth reaches 1.0 via NowLoadingBarStep before NowLoadingBarSteEnd and DeleteNowLoading. The last two calls alone can hang on a partial load. NowLoadingBarSteEnd sets the count and rate only (object/menu/nowload.cpp:739–742). The loop clamps width to the target and requires both full width and EndFlag to release the waiter (269–281, 393–399).
   - **Menu and title failures.** Under object/menu, menuop.cpp:508/513/2020, title.cpp:2670 and menusys.cpp:12505/12515 exit on allocation or buffer sharing failures, as does object/world/editmenu.cpp:1296/2310 for message allocation. menuchr.cpp:8457/8546 exits on character asset or arena preparation failure and missing required texture reads. Check partial initialization before attempting recovery.
   - **Runtime failures.** runtime.cpp:44 forwards exit__2 to std::exit. script/runscript.cpp exits on script errors including stack overflow and invalid operands. Explicit aborts such as memory/mg_memory.cpp invariant failures bypass atexit.
   - **Deliberate capture and replay exits.** render/mglib.cpp:2434 exits with screenshot status. test_hooks.cpp exits 2 for invalid stress or roster runs (235/883), bad jump or item (1195/1202), lost scene control or actors (2170) and unclassified floors (2627). Stress failure first shuts down the renderer. Performance completion exits successfully (2224).

### Cold acceptance

From the checkout root after the requested build, run `python tools/pc-build/test_cold_campaigns.py`. The default data argument points at the logical data directory beside the installed data.zip and data.json. Override with `--data DIR` for another conversion.

The driver locks byte zero of .kazarov-build.lock across all four launches, clears inherited DC2 and KZ overrides and uses per-child app-data and temporary directories with dummy SDL audio. It generates manual saves at field control with campaign::Save, assigns canonical filenames 0 and 1, then copies both into each cold profile. Each cold process jumps to title with one DC2_LAUNCH_SAVE selection. Require one correct handoff, matching live gameplay fields and an unchanged catalog. The catalog check covers these scripted launches only. Autosave is disabled by configuration and --jump, so launcher autosave remains untested. Fixture creation requires a named replay, jump, marker and empty catalog. No player saves are inputs.

The driver retains the printed cold run directory for diagnosis. After recording results, the specific disposable run directory can be removed from windows-native-build.

Choices for reproducibility were seed 1234, idle scripted pad, native 60 Hz with interpolation off, offscreen 640×360, fast load, skip events, invincibility and a 600-frame cap. The test measures 30 consecutive wall-clock update intervals at field control. Loop time starts after GamePrepareJump and ends at sample 31. Process time includes host startup, all 600 frames and shutdown. These unpaced timings do not measure live display performance. Resource counts describe engine arenas and textures, not total process or GPU residency.

First pass in `../windows-native-build/cold-r3aut55h`. Each profile retains run.log and result.json.

| Cold slot | Destination | Character / Max melee / ranged | Gun repairs / money | Frame | Loop / process ms | Median / p95 µs | Active arenas / leases | Mapped bytes | Textures / images |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| A | Dungeon 1 floor 4 | 0 / 1 / 22 | 5 / 1234 | 55 | 1653 / 20798 | 3573 / 4511 | 63 / 50749 | 114505200 | 139 / 139 |
| B | Town 0 | 0 / 2 / 24 | 14 / 5678 | 33 | 997 / 20960 | 2981 / 4742 | 35 / 29597 | 118880128 | 129 / 129 |

Repeat pass in `../windows-native-build/cold-gm3rfk8s` reproduced both gameplay records, sample frame numbers and all reported resource counts. Both runs had zero over-budget arenas. Repeat loop times were 1620 ms for A and 968 ms for B.

### R1 review 1

Both requested changes were valid. The driver now uses the WSL build's nonblocking byte lock. A separate Python process attempting the same lock received PermissionError during acceptance and acquired it after completion. Fixture errors use a separate cold-fixture prefix so they cannot be parsed as gameplay samples.

The WSL2 build with -Tests completed in 45.57 s. The four tests above plus PlatformPad.* passed (11 tests in 124 ms), including worker replacement and retirement. After sandbox access failures, the build and tests ran outside the sandbox with disposable test profiles.

Cold acceptance passed in ../windows-native-build/cold-bzxfd9ml. Both loads matched the table's gameplay fields, frame numbers and listed resource counts, with zero over-budget arenas. A recorded 1479 / 20642 ms loop / process and 4072 / 5516 µs median / p95. B recorded 893 / 21064 ms and 2742 / 3712 µs respectively. Comparison to the historical table was manual. The driver still checks against freshly generated fixtures.

### R1 review 2

Both inventory omissions were valid. The worker notes above correct the Windows stack assumption and explain why setting the completion rate alone cannot release a partially filled bar. These are source findings. The cold test does not force a failed load or invalid registry. The earlier failed run in ../windows-native-build/cold-h7epyuu1 stopped at the missing game data check.

The WSL2 incremental build with -Tests completed in 1.19 s. All 26 focused tests passed in 1179 ms using a disposable profile. The review 1 filter was extended with EeKernelThreads.*, NowLoadingMemory.*, TestHooks.FastLoadingOnlyChangesTheLoadingBarCompletionRate, FishingRewards.* and FishingTiming.*.

Cold acceptance passed in ../windows-native-build/cold-jmhyqkq9. The run directory includes gtest.log, R1-review2-build.log and R1-review2-cold.log. Manual comparison confirmed both slots matched the original table's gameplay fields, sample frames and listed resource counts with zero over-budget arenas. A recorded 1627 / 19624 ms loop / process and 3798 / 5529 µs median / p95. B recorded 914 / 20287 ms and 2539 / 3644 µs respectively.

Physical controller, hotplug and visual quality — NEEDS MANUAL CHECK.

## R2 separate lifetimes

| Item | Done when | Evidence |
| --- | --- | --- |
| 1. Reusable selection | Two distinct requests reach the right campaign | DONE at campaign load. WSL2 build_windows_native.ps1 -Tests completed in 18.10 s after correcting the fixture writer's create-only setup. All 16 focused tests passed in 289 ms. See ../windows-native-build/R2-1b.log and R2-tests-1b.log. |
| 2. Mode outcomes and host shutdown | Quitting from Home and closing during gameplay each shut down once | DONE for scripted title Quit and injected SDL close at language selection and field control in both campaigns. Mouse polling passed a direct SDL test. Live mouse and event movie close remain NEEDS MANUAL CHECK. See R2 review 1. |

SessionRequestsRescanAndConsumeOnlyTheSelectedSlot loads maps 10 and 11 with distinct play times in one process, rejects full paths, traversal, corrupt and missing slots, then retries. The game thread owns a single pending request since title callbacks take no arguments. Run reads the WPF filename and language once and clears only the filename so a graphics restart inherits the language. An invalid selection reports LoadFailed and stays at title. The existing title serves as Home until R3.

### R2 acceptance

Item 1 landed in c5f96c7e. Item 2 keeps startup and teardown in Run. PumpHost signals the first stop reason. MainLoop uses the existing cleanup ticks, LoopExit and mode retirement before returning. Only a returned Restart triggers relaunch. Registry failure returns StartupFailed. On an article model load failure the dungeon sets the completed count, recomputes the full bar target with NowLoadingBarStep, then deletes the loading worker before returning LoadFailed. These failure paths and actual graphics relaunch were not forced in the offscreen run.

Windows denied access to the existing darkchronicle_tests.exe during staging after linking. Left that executable untouched. Temporarily directed only stage() to ../windows-native-build/R2-stage under the original build lock and restored the script afterward. The WSL2 incremental `./tools/pc-build/build_windows_native.ps1 -Tests` completed in 30.16 s including staging. See ../windows-native-build/R2-staged.log. Use the R2-stage binaries for this evidence.

All 24 focused tests passed in 998 ms. R2-stage/R2-gtest-c5cdfb8f-e59e-4b20-ad25-a03a711a1ff2/gtest.log records the filter and results.

```
SaveSlotTest.SessionRequests*:SaveSlotTest.CampaignReplacement*:SaveSlotTest.InvalidDungeonExtension*:SaveSlotTest.PendingSpawn*:InputStartup.Shutdown*:DataRead.ModeRetirement*:NowLoadingMemory.*:TestHooks.FastLoadingOnlyChangesTheLoadingBarCompletionRate:PlatformPad.*:SessionControl.*:DesktopUi.*
python tools/pc-build/test_cold_campaigns.py --sessions --build ../windows-native-build/R2-stage
```

The driver passed in R2-stage/cold-8h2t4zsx. It used separate offscreen processes and disposable profiles at native 60 Hz with interpolation off. The quit profile used scripted title navigation and explicit confirmation. Each cold load selected exactly one filename and matched its generated fixture with unchanged catalog bytes and zero over-budget arenas.

| Slot | Live destination | Character | Melee / ranged | Repairs | Money | Frame |
| --- | --- | --- | --- | --- | --- | --- |
| A (0) | Dungeon map 1 floor 4 | 0 | 1 / 22 | 5 | 1234 | 55 |
| B (1) | Town map 0 | 0 | 2 / 24 | 14 | 5678 | 33 |

The quit, A and B run.log files each recorded one trigger, one Quit return, then one stop each for input, audio, renderer and window in order. Gameplay close used SDL_EVENT_WINDOW_CLOSE_REQUESTED after field control. The same-process playable switch belongs to R3. Physical controller, hotplug and visual assessment remain NEEDS MANUAL CHECK.

### R2 review 1

All four findings were valid. In 17a59a33 both presentation paths and PumpHost share the same close handler. SessionControl.MousePollSignalsQuitForWindowAndMenuClose sends SDL window close and Quit separately through the mouse poll and checks the stored outcome. In 1c48d702 the selector releases its loaded texture block and resets pad state on cancellation or confirmation. A stop skips remaining fades and returns before registry loading. Event movie shutdown follows the existing end-of-playback cleanup.

Windows again denied reads of the existing darkchronicle_tests.exe after linking. I left it in place and temporarily redirected staging to ../windows-native-build/R2-review1-stage under the original lock. The WSL2 build completed in 24.23 s on retry. The build script is restored. See ../windows-native-build/R2-review1-build.log and R2-review1-staged.log.

```
./tools/pc-build/build_windows_native.ps1 -Tests
python tools/pc-build/test_cold_campaigns.py --sessions --build ../windows-native-build/R2-review1-stage --data E:/ChronicleTwo-Data/data.zip
```

The filter above plus MovieGlue.* and MoviePlayer.* passed all 44 tests in 1880 ms. Four initially skipped until I extracted movie/l5logo.mp4 from the converted archive under the disposable test profile's data directory and pointed KZ_MOVIE_OUTPUT at that profile. See R2-review1-stage/gtest-44c4dc11-6fe3-4939-8636-bc26f006a72f/gtest.log.

Offscreen acceptance passed in R2-review1-stage/cold-8d4bunvf. The selector run omitted both --jump and DC2_LAUNCH_LANGUAGE and injected close during its first frame. Selector, scripted title Quit and gameplay closes in A and B each returned Quit and stopped input, audio, renderer and window exactly once in order. Both slots matched the table above with unchanged save bytes and zero over-budget arenas.

NEEDS MANUAL CHECK — close during an actual event movie (the movie tests cover playback, not this transition), live mouse Quit and window close with the pointer or fixed camera active, physical controller, hotplug and visual quality.

### R2 review 2

The language finding was valid. CreateProcessW inherits the environment on graphics restart. Clearing DC2_LAUNCH_LANGUAGE forced the selector to reopen. In d4fc1acd MainLoop still consumes initial_language once per process with std::exchange. Run clears DC2_LAUNCH_SAVE to prevent another automatic load.

Windows denied reads of the existing test executable during staging. I left it untouched, temporarily redirected stage() to ../windows-native-build/R2-review2-stage under the existing lock and restored the script. The WSL2 build completed in 21.60 s (../windows-native-build/R2-review2-staged.log).

```
./tools/pc-build/build_windows_native.ps1 -Tests
python tools/pc-build/test_cold_campaigns.py --sessions --build ../windows-native-build/R2-review2-stage --data E:/ChronicleTwo-Data/data.zip
```

All 44 review 1 tests passed in 1873 ms with the logo fixture in the disposable profile (R2-review2-stage/gtest-06dfedc8-c447-4e70-a58d-6f873e93df43/gtest.log). Offscreen acceptance passed in R2-review2-stage/cold-v4xfuf9n. A and B matched the table above with unchanged save bytes and zero over-budget arenas. Selector close, title Quit and both gameplay closes each returned Quit and stopped input, audio, renderer and window once in order.

NEEDS MANUAL CHECK — launch from WPF with a disposable slot and a preset language other than the first entry. Apply a graphics change requiring restart. Verify the game returns to title in that language without opening the selector or reloading the slot.

## R3 playable Home

| Item | Done when | Evidence |
| --- | --- | --- |
| 1. Home and catalog | Cancel or fail a load and successfully retry | DONE in 5911e474 and verified below |
| 2. Confirmed session exit | A to Home to B to Home to A in one process | DONE in b5c7de06 |
| 3. Input replay | Pass the sequence with controller and mouse, including a cancelled or failed load and successful retry | DONE on both input paths |

Use DC2_NATIVE_HOME=1 for the development shell inside the existing title loop. Keep normal WPF, headless, direct jump and replay paths. Automated Home tests opt into a title jump with a disposable home.fixture marker. Use the existing costume and campaign transitions. Keep the existing WSL lock and temporarily stage to ../windows-native-build/R3-stage to avoid the test executable access issue recorded in R2.

NEEDS MANUAL CHECK — physical controller, hotplug, live mouse feel and visual quality.

Item 1 — WSL2 build_windows_native.ps1 -Tests completed in 107.39 s (R3-home.log). DesktopUi.*, SessionControl.*, MenuMouseInput.* and SaveSlotTest.*Session* passed 44/44 in 272 ms (R3-stage/R3-home-tests.log). End-to-end retry is checked in item 3.

Item 2 — 5911e474 introduced the shell. With Home enabled, the pause Quit row becomes Return to Home and reuses the unsaved-progress warning with Cancel selected. Confirm closes the menu normally, then runs town PreExitLoop or the dungeon exit tick, LoopExit and RetireModeResources before resetting campaign, voices, arrival tracking and input. Manual and arrival writes are synchronous on this same thread. The two MainLoop subscriptions persist once across visits.

After adding the renderer header for the frame trace, WSL2 build_windows_native.ps1 -Tests completed in 44.06 s (R3-exit2.log). The item 1 filter plus SaveSlotTest.*Arrival* and SaveSlotTest.*Floor* passed 49/49 in 871 ms (R3-stage/R3-exit-tests.log). R3-stage/cold-ymbtjsks/controller/run.log shows load cancellation, retry, A/B/A control at frames 276/714/1196 and retirement at 533/992. Cold state and save bytes matched. Live arenas were 63/40/67, over budget 0 each. Growth analysis belongs to the R9 soak.

### R3 acceptance

Item 3 passed on the WSL2 build staged in 12.04 s. See ../windows-native-build/R3-replay.log and R3-stage/R3-replay-tests.log. All 49 item 2 focused tests passed again in 883 ms. The temporary staging change was restored. WPF and packaging are unchanged.

```
./tools/pc-build/build_windows_native.ps1 -Tests
python tools/pc-build/test_cold_campaigns.py --home --build ../windows-native-build/R3-stage --data E:/ChronicleTwo-Data/data.zip
```

See ../windows-native-build/R3-stage/cold-p5b7ryeq/ under A, B, controller and mouse for run.log, input and configuration. Each input replay used a single offscreen game process at 640x360, native 60 Hz, interpolation off, autosave disabled. Both cancelled Load Game, reopened it and loaded A. Both cancelled the progress warning once and then confirmed it on each return. The mouse profile bound Mouse4 to the menu action and used left and right clicks. No live profile was used.

| Script | A control | Dungeon retired | B control | Town retired | A control again |
| --- | ---: | ---: | ---: | ---: | ---: |
| Controller | 276 | 533 | 714 | 992 | 1196 |
| Mouse | 275 | 532 | 713 | 991 | 1195 |

Both matched fresh launches for destination, character, both equipped weapons, repair inventory and money. A was dungeon 1 floor 4, character 0, weapons 1/22, 5 repairs and 1234 money. B was town 0, character 0, weapons 2/24, 14 repairs and 5678 money. The save catalog stayed byte-identical. Active arena counts were 63/40/67 on both paths with zero over budget. The two A visits had 139 textures and images each. These short runs do not establish long-term memory stability. Full suites and soak deferred to R9.

NEEDS MANUAL CHECK — physical controller and hotplug, live pointer, visual layout, audio transitions and on-screen presentation. The automated route exercised Load Game and return. It did not exercise New Game, Home Quit, an invalid slot or a dungeon initialization failure.

### R3 review 1

Both requested fixes apply. With Home enabled, the first Quit or Restart supersedes a pending ReturnHome or LoadFailed. Other stops retain their original priority. The existing first-stop test still covers Home disabled. The new test covers both terminal outcomes in both Home transitions.

Scripted exits can leave the default menu destination. Retire the campaign before that destination redirects to title when DebugFlag is zero. Leave the developer menu alone. For a repeatable check, the disposable replay sets the same scene exit_flag used by scripts after dungeon control begins. It skips the pause menu and loads B through Home.

The first scripted replay in `cold-vp8ln73j` failed to reach B. The test hook for `--jump title` enables DebugFlag, so the default destination was the developer menu. Only the exit-flag fixture clears that flag at startup to reproduce normal play. Other jumps keep their existing behavior.

Rebuilt with `./tools/pc-build/build_windows_native.ps1 -Tests` through WSL2 in 56.48 s, then 41.15 s after correcting the fixture. Reused the R3-stage workaround with the original build lock and restored the staging script. The sandbox denied executable access on the first attempt. Both builds passed 50/50 focused tests with the item 2 filter, in 903 ms and 927 ms respectively. See `../windows-native-build/R3-review-build2.log` and `R3-stage/R3-review-tests2.log` for the final build. WPF and packaging are unchanged.

The R3 acceptance command above passed with disposable profiles under `R3-stage/cold-_mycvzoh` (see `../windows-native-build/R3-review-replay2.log`). Controller and mouse each cancelled and retried Load Game, matched cold A/B/A at the same control frames as the table above and stayed within arena budgets. The close-return run confirmed Home, received the SDL close and shut down input, audio, renderer and window once in order with no Home retirement. The exit-flag run retired dungeon A exactly once before loading town B and matching its cold gameplay fields. All four Home runs preserved the catalog byte for byte.

## R4 · Shared services

Native Home now shares the PC settings editor, binding capture, gameplay rules and save catalog with the running game. The Profile page sets the next launch language and writes save backups. See the [profile audit, reproduction steps and results](unified-native-r4.md).

The isolated WSL2 build passed 229 focused tests, four offscreen Home settings runs and the R3 campaign replays. All five copied slots loaded and matched the ZIP contents byte for byte. The live profile and regular executables were left in place.

## R5 · Native content management

The [native pack manager](unified-native-r5.md) preserves existing datapack locations and priority. The isolated WSL2 build passed 231 tests from 15 suites in 8.29 s. The existing opt-in background read latency benchmark stayed disabled. Nine offscreen mod replays covered priority changes using controller and mouse, upload provenance after restart, broken ZIP isolation, safe mode, disabling everything and enabling one healthy pack. All four R4 Home runs and the R3 campaign replay suite passed with copies of the existing packs.

The two enabled packs contained 159 files and 155 PNGs, with zero conflicts or errors. All five together contained 195 files and 182 PNGs, with 31 overridden paths and zero errors. Nine warnings in the active set and 31 in the full set came from model textures without base PNGs. The renderer confirmed HD World replacements in the title, dungeon and town. A separate disposable Ixion setup selected the first passenger car at scene entry for town 120. The capture showed Rosé and confirmed eight Rose Scout texture uploads. Only the fixture script set the car counter.

Local results live under `R5-stage` in `r5-final.log`, `mod-home.log` and `home.log`. R6 covers final visual styling and the display and physical input matrix.

## R6.1 · Native Home and original Extras

The animated title and original prompt lead to one Home screen. New Game, Continue, Extras, Options, Gameplay, Profile, Mods and datapacks, and Quit occupy the right side. Press Left to reach Information at the lower left and Right to return to the previous row. The original menu plates, type and animated pointer follow the same cached [Yoga rectangles](../../game/src/ui/home_layout.cpp) used for mouse input. The layout uses a 1920×1080 reference, the visible Menu viewport, and the existing title button offset.

Extras reads valid campaign unlock flags, costume bits and completed standalone Extras records from either card. Spheda Practice Area and Free Race keep the original slot picker and game loops. Cancelling the picker restores the selected extra. New Game keeps costume selection. The retail minigame and costume screens and PC Settings retain their own controls.

## R6.2 · Information

Updates shows the build version from the launcher release history and the current launcher offer, if connected. A standalone run explains why it cannot check for downloads. R8 still owns installation and migration. Release Notes uses the same history embedded at build time. Scroll with Up, Down or the wheel. Use Left and Right to choose Previous, Next or Back. Credits covers the original game, the upstream projects, the Windows fork and Home covers.

## R6.3 · Checks

The Windows x64 offscreen build ran with native 60 Hz and interpolation off. The [R6 replay](../../tools/pc-build/test_r6_home.py) exercises the Home pages using controller, keyboard and mouse scripts at 640×360, 576×360, 840×360 and 1280×360. It checks invalid-slot refusal, page navigation, release note paging, update cancellation with a simulated offer and confirmed shutdown. SDL virtual controller replacement is covered separately. Physical hardware and live window checks remain open.

Disposable campaign copies reached the opening cinematic, Free Race arena and the first Spheda hole. The Spheda fixture enabled both minigame flags on a test copy. A damaged autosave with a readable header returned to Home and a manual slot loaded in the same process. The cold campaign replay checked dungeon → Home → town → Home → dungeon and verified the saved inventory, location and Gilda against separate launches. The profile, mod and title tour replays also passed.

From a provisioned checkout with the converted archive in `DC2_DATA_ZIP`, run the R5 build and replay commands with `R6-stage` and add the following checks.

~~~powershell
python.exe -B tools/pc-build/test_r6_home.py --build $stage --data $env:DC2_DATA_ZIP
python.exe -B tools/pc-build/test_profile_home.py --tour --build $stage --data $env:DC2_DATA_ZIP
~~~

Use the focused filter `TitleLettering.*:DesktopUi.*:PcOptionsAudio.*:PlayerProfile.*:*TitleMenu*:MenuInput.*:InputStickSettings.*:SaveSlotTest.*:GameMenuLayout.*:SessionControl.*` in the stage. Set `DC2_DATA` to the converted archive, `DC2_TEST_SAVE_COPIES` to a directory of copied campaign JSON files and `DC2_R4_PROFILE_COPY` to a test profile. All 131 enabled tests passed with those fixtures.

## R7 · First run and launcher parity

With `DC2_NATIVE_HOME=1`, [startup](../../game/src/main.cpp) checks the requested data first. A healthy installation skips setup. If that path fails, the profile's `game-data.json` can point to a validated installation for the same request. Explicitly changing the requested path does not reuse an unrelated profile selection. The [probe](../../game/src/platform/native_setup.cpp) checks the version marker, archive size and entry count when supplied, opens the mount and parses representative character, texture and gameplay documents. The game reuses the mount for indexing. This is a quick startup check. Use `dc2data check` for full archive verification.

The [setup screen](../../game/src/platform/setup_window.cpp) draws on the same SDL window using Win32 and the bundled message font before the Vulkan renderer starts. Select a PAL ISO, DATA.HD4 in a disc folder, or an existing data.zip or data.json. The Windows file picker handles source selection. Keyboard, mouse and D-pad controls work on the setup menu. Check again probes the original path after external repairs. Headless or scripted runs with missing or damaged data exit with code 3.

Each import runs the matching dc2data.exe in a new profile imports directory. The game target builds that helper because its embedded gameplay document digests must match assets/data.zip. The client reads the worker's overall weighted estimate from import.log once per second, displays elapsed time and archive bytes, and uses an activity indicator until the first estimate. The estimate stops at 99% until the helper exits. The client verifies the result before persisting the location. Cancellation stops the owned worker and cleans up the current attempt. A process or power interruption can leave an unreferenced imports folder. Keep the selected directory when cleaning up.

Home continues to use Options for display, audio and bindings, Gameplay for balance, Profile for language and backups, Continue for saves, Mods and datapacks for pack order and validation, and Information for release notes. Independent installation of updates belongs to R8.

### R7 verification

Build with `python.exe -u tools/pc-build/build_ct_wsl.py --stage-name R7-stage --jobs 8 --target darkchronicle --target darkchronicle_tests`. Run the R6 checks in that stage and add the tests below.

- Set `DC2_SETUP_TEST_DATA` to a valid converted archive. Add `PlatformFirstRun.*:PlatformConfig.RejectedDisplayModeRestoresSavedGeometryButKeepsOtherEdits:PcOptions.*` to the R6 filter. 173 tests passed, including hidden SDL menu retry and exit, simulated display refusal with persisted rollback, rebinding and three virtual pad replacements.
- Set `DC2_SETUP_TEST_ISO` to a local PAL ISO and run `PlatformFirstRun.NativeImportRetryAndReopen` separately. This optional integration test writes several GiB to temporary storage. It exercises a bad source, cancellation, retry, import and reopening while preserving a pre-existing damaged archive.
- Offscreen runs checked empty and truncated installations, remembered data through Home, profile settings, backups, pack validation and renderer uploads, title tours, the four aspect ratios, and dungeon → Home → town → Home → dungeon with copied saves.
- Outstanding hardware checks include the real Windows file picker, physical controller replacement, live monitor changes and inducing a Vulkan startup failure. The reset settings are tested without causing a GPU failure.

## R8 · Native updates, migration and optional music

Signed packages carry Game/unified.json. The client enters Home directly and resolves the original per-user playtest profile. Explicit test paths still take priority. The existing executable name remains a bootstrap for shortcuts. Home owns update state, prompts, channel selection and progress. A small self-contained .NET helper handles the original signature format and Windows file replacement without opening the WPF interface.

Information → Updates starts a manual check or download. Manage includes channel selection and offline restore. Confirmation defaults to Cancel. The helper checks the running game path and clean exit, takes an exclusive lock, validates staging, saves the managed program files and journals the swap. Restart the root executable after interruption to restore the previous files. Keep backups until the replacement is working. The user profile remains outside the transaction. Original WPF builds cannot acquire the new retry logic until they upgrade.

Profile → Title music links to MEGA only on request and imports the extracted folder locally. The importer validates playable files, converts the supplied AAC recording to PCM on a worker, skips existing recordings and publishes complete files under soundtrack/home. The playlist reloads on entering Home. No remote folder access is required at startup.

### Local verification

- Built with WSL2 into R8-stage. 174 targeted tests passed. The separate ISO extraction case was skipped in this run. The optional DC2_TEST_TITLE_MUSIC fixture exercised all three local originals, repeat import and rejection of an invalid WAV.
- The profile suite passed including matching mouse and controller settings, language and save backup. The Home suite passed controller, keyboard and mouse at 16:9, 16:10, 21:9 and 32:9, cancellation of an offline offer and confirmed exit.
- [Migration runner](../../tools/windows/test-unified-update.ps1) passed 20 checks against signed local preview.4 and preview.5 builds. The test used the legacy staging and swap routines with local components. It rejected a tampered manifest, checked the active-game lock, stopped a child between Game and metadata replacement, recovered twice, restored preview.4, upgraded again and checked handoff to a real offscreen game process. The copied saves, settings, mods, datapacks and loose Game file matched their original hashes. One earlier legacy swap encountered a transient folder lock and restored the old installation. The native helper retries short sharing violations.
- Offscreen captures verified the packaged entry point, song credit, Title music controls and Updates reaching current on the signed local feed. Public GitHub delivery, interactive browser and folder selection, and a visible update and automatic relaunch from the installed shortcut remain on the R9 checklist. No release was published.

## R9 · Release verification

The Windows starter keeps the DarkChronicle.Launcher.exe filename so old shortcuts and signed updates keep working. It stages the workstation build or starts the packaged game and handles update operations. Native Home owns the UI. The WPF project, its fonts and the old PowerShell launcher have left the source tree. Only the migration tests compile the retired swap code. Profile now controls Discord Rich Presence through the existing launcher.json field. Enabling requires a restart. Disabling stops the worker immediately.

### Reproduce

Use [backend checks](backend-replay.md) with a disposable copy of the save and pack fixtures, then [signed migration and restart checks](../../tools/windows/PLAYTEST-RELEASES.md). Run the following commands from the checkout. Set $data to a converted game archive outside the build. Use a copied optional soundtrack directory for DC2_TEST_HOME_MUSIC or leave it unset.

~~~powershell
python -u tools/pc-build/build_ct_wsl.py --stage-name R9-stage --jobs 8 --target dc2data --target darkchronicle --target darkchronicle_tests
$stage = (Resolve-Path ../windows-native-build/R9-stage).Path
python -B tools/pc-build/test_cold_campaigns.py --build $stage --data $data --sessions --home
python -B tools/pc-build/test_cold_campaigns.py --build $stage --data $data --soak --loads 75
python -B tools/pc-build/test_profile_home.py --build $stage --data $data --tour
python -B tools/pc-build/test_mod_home.py --build $stage --data $data
python -B tools/pc-build/test_r6_home.py --build $stage --data $data
~~~

### Campaign and memory results

Each run warms both saves and alternates A and B in one process. The fixture compares the gameplay fields with separate cold launches. It cancels and retries loading, cancels each return before confirming it, checks the destination and retained actors, and compares the save catalog byte for byte. Cold and repeated loads matched R1 for character, weapons, repairs, money, map and floor. The final candidate completed 77 visits and 76 returns. The earlier R9 build also completed 77 visits with optional music and 127 without. All measured 30-tick gameplay windows had 30 presents, native 60 Hz selected, interpolation off and no title music active. Three listeners remained registered. No tracked actors survived retirement.

| Cold launch | Sample frame | Loop ms | Process ms | Median / p95 µs | Active arenas | Textures / images |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| R1 dungeon | 55 | 1653 | 20798 | 3573 / 4511 | 63 | 139 / 139 |
| R9 dungeon | 55 | 1568 | 6009 | 4093 / 5075 | 63 | 139 / 139 |
| R1 town | 33 | 997 | 20960 | 2981 / 4742 | 35 | 129 / 129 |
| R9 town | 33 | 945 | 4722 | 2917 / 4285 | 35 | 129 / 129 |

The offscreen tests use seed 1234. Process time includes 600 frames and shutdown. Other tests ran concurrently on the R9 host. Treat these as individual measurements. The dungeon p95 rose by 564 µs and the town p95 fell by 457 µs. Neither run measures paced display latency. R1 did not collect process memory, GPU residency or return latency.

- Confirmation to the Home menu event took 92 ms median, 116 ms maximum in the final run. This ends before the fade is fully visible. The 127-visit run measured 86 and 108 ms.
- After warm-up, dungeon and town held 66 and 39 active arenas, 24 and 10 tracked actors and 139 and 129 textures respectively. No arena exceeded budget. DXGI process-local residency stayed at 294.7 MiB across both adapters. Shared usage ranged from 139.75 to 143.75 MiB on the final run. Process handles ended at 423.
- Final private commit ranged from 1.51 to 2.26 GiB. The 25-measured-load test tripped the strict increasing heap-block check. Around visit 25 the Windows process heap gained about 512,000 busy blocks and 50 MiB. The same change occurred once in the 127-visit run with music disabled. Its allocation site remains unknown.
- Keep the short-run failure visible. The default now measures 75 visits so the test covers the period after that jump. The monotonic check remains. With at least 60 measured loads, compare the first and last four samples of the second half for each destination using medians. Fail on increases over 4 MiB busy heap, 5,000 busy blocks, 8 MiB per GPU memory segment or four handles. The final run showed −1.84 MiB and +0.91 MiB busy and +288 and +289 blocks. The longer run showed less than 1 MiB busy growth for each destination. Windows heap counters cover only the default heap. These results bound observed growth over the test window and cannot exclude small leaks.

### Release checks

- 1,166 native tests passed across 17 groups. The raster build skipped one ray scene case. Seven R8 comparisons matched for combat, weapon timing, held input, dense encounters, boss, later encounters and town. The overlapping focused check passed 174 tests. Optional retail ISO reimport required a separate disc fixture and was skipped.
- Scripted controller, keyboard and mouse navigation covered 16:9, 16:10, 21:9 and 32:9. Verified virtual controller replacement, rejected display mode rollback, malformed pack handling, profile backup, unknown preference preservation, Discord toggle persistence, controlled shutdown and scripted exits. The earlier R9 pass included two tours of all 22 views and a real renderer pack upload after restart.
- Twenty migration checks passed with signed preview.4 and a local signed preview.5 feed, including interrupted replacement, repeated recovery, rollback, upgrade and preserved hashes for the copied profile, settings, saves, load order and loose mods. A real private Windows desktop opened two 1920×1080 Vulkan swapchains across a repair and automatic restart. The test uses a damaged copy of the guide and invalid initial display dimensions. The anonymous GitHub check reported current. The candidate has not been published or downloaded from GitHub.
- Manual follow-up covers physical controller hotplug, live monitor changes, audible playback, browser and folder picker interactions. The automated restart uses the installer protocol and a clean SDL close. It does not click the final confirmation on the user's desktop.

## R10 · Native plugins

The [GeoraMod SDK v1 guide](native-plugins.md) covers the audit, installation and Windows x64 C interface. Hosts load only explicitly approved DLLs from the profile. The game publishes 38 event kinds plus mode begin and end. Only the optional supply command can change inventory through this interface. Existing datapack counters retain their save format.

- Built the game and tests with WSL2 in a separate R10 stage. The 17 native groups passed 1,166 tests. The raster build skipped the ray scene case. Five replay harness tests passed.
- Compiled the standalone sample as C11 and C++20. The mixed profile loaded the C++ version while ignoring both an unlisted DLL and a plugin manifest inside a counter pack. Home exposed the selected plugin's status. A scripted mouse replay now targets the six-row mod menu. Reordering, conflict checks, real texture uploads after restart, invalid ZIP fallback, disabling and re-enabling packs passed.
- Tested mismatched hashes, invalid paths, missing files, duplicate IDs, invalid permissions, malformed configuration, disabled entries, incompatible declared and returned ABIs and safe mode. A separate inventory test verified read-only denial, credited kills, delayed insertion, invalid IDs and quantities, a full bag, nested reward denial, the 64-request bound and cancellation.
- Two read-only DLLs ran through 77 alternating dungeon and town visits with disposable saves, two warmups and 75 measured visits. The save catalog remained byte-identical. All mode callbacks balanced and shutdown ran in reverse order. Return to the Home menu event took 73 ms median and 95 ms maximum. The R9 mid-run heap increase remained visible. In the second half the dungeon and town busy heap medians decreased by 270,321 and 528,160 bytes respectively, with 248 and 261 more blocks and unchanged median handle counts. This bounds growth over the measured window.
- These were offscreen runs with scripted input. They do not establish safety for untrusted code. R10 introduces no automatic download or approval of DLLs.


## R11 · GeoraMod

[GeoraMod](unified-native-r5.md) is the sole content manager. The legacy directory is available only to the explicit importer. Content inside GeoraMod keeps its virtual paths and schema 1 priority order. Only [approved native plugins](native-plugins.md) can opt in to the ABI 1 settings callback. The approval file remains separate from editable preferences.

- The Windows x64 WSL2 stage passed 1,167 native checks and five replay harness checks. The raster build skipped one ray scene test.
- The R11 offscreen replay imported a folder and a ZIP, checked the legacy tree byte for byte, then deliberately broke its old order file. The GeoraMod copy continued to supply the rendered texture. Native checks covered cancellation, overwrite protection and preview pixels.
- Controller input opened a pair of different 512 by 512 PNGs, a dependency report with good and reversed order, and a Battle Wrench comparison. The test override added four WHP and three attack. The base data stayed unchanged. Item comparisons show file changes before balance rules. Models currently have metadata only.
- Editing, discarding, saving and reloading settings kept unknown fields and permissions intact. Invalid schemas and unmet plugin versions prevented initialization. The independently packaged Field Journal example started with its default values when enabled in an isolated profile.
- Repeated the mouse load order, conflict, safe mode, upload and invalid ZIP checks plus native plugin validation and a three-visit dungeon, town and dungeon replay. These tests used scripted inputs. The active play build and profile were excluded.


## R12 · Developer Mode

[Developer Mode](developer-mode.md) is opt-in under Home → Information. Each lab run uses its own save root and returns to the same Home process. The tools browse the active GeoraMod mounts, trace gameplay and actor events, and export local JSON reports with game-thread timings.

- The WSL2 Windows x64 raster stage passed 1,172 native tests across 17 suites and five replay harness tests. One ray scene test was skipped. The GeoraMod migration, settings, permissions, preview, dependency and comparison replay also passed.
- The seven-floor roster sweep covered 53 waves. A native 60 Hz offscreen run with interpolation off recorded 300 input ticks in Underground Channel including analog movement, replayed the recording through the position checkpoints and returned to Developer Mode after each visit. A truncated copy reported divergence at tick 49.
- With autosave enabled in the disposable campaign profile, no lab autosave event appeared, the setting remained enabled and the original save fixture stayed byte-identical. Native checks covered save root, seed and invincibility restoration, capture limits and SDL pause, step and stop events.
- The exported report contained 286 events and 1,345 timing samples. A separate Mount Gundor run opened the actor history and paged through it. The browser displayed a PNG from a mounted GeoraMod ZIP. Other formats have metadata only.
- Scripted input and fast loading verify behavior. Physical controller testing and GPU execution timings are outside these results. The active play build and profile were left alone.

## R13 · GeoraMod WebAssembly evaluation

[Evaluation and reproduction steps](wasm-evaluation.md) cover the optional Windows x64 interpreter, limits, permissions and [Trail starter](../../examples/wasm/trail.c). Keep the interpreter disabled in standard builds pending independent review and multi-plugin stress testing.

- All 38 event kinds passed synthetic dispatch. Five counter trials measured 104.42 ns per Wasm event and 31.83 ns per DLL event at the median. Three Dungeon Lab runs measured 18.1 µs and 2.0 µs respectively across 16 callbacks per run.
- The 300-tick Home replay exported timings for both runtimes. Faults, approval pins, safe mode, settings, state reload, malformed state preservation and deferred grant tests passed.
- Both isolated builds passed 84 checks across eight suites using five archived save copies and two test mods. The default build refused the Wasm entry and continued dispatching native events. The WSL2 cache was returned to its default configuration.

## R13 follow-up · Regular Windows development build

The [internal review and load tests](wasm-evaluation.md#regular-build-review-and-verification) support enabling the interpreter for explicitly approved modules. The development build now includes Wasm. Use `DC2_DISABLE_WASM=1` for a session without Wasm or `DC2_DISABLE_MODS=1` for full safe mode.

Seven seeds exercised 112 generated profiles. Tests covered shared tick budgets, state-write retries, preservation of an external edit, and a Dungeon Lab run with 32 observers. All 85 focused tests passed in the regular configuration. Executable plugins remain opt-in. No campaign save changes or automatic mod installs are required.
