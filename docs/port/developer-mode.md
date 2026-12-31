# R12 · Developer Mode

Open **Home → Information → Developer Mode** and switch it on. The switch lasts for this process. The tools use the same window, input, renderer and title session as the campaign. The game does not send reports or recordings anywhere.

## Dungeon Lab

Choose a starting dungeon with left or right. Enable invincibility if needed. Select a recording limit or leave it on manual stop, then choose **Start and record**. The [seven lab floors](dungeon-lab.md) use progressive equipment and seed 1234. The normal exit and L1 + R1 + Select shortcut advance the tour. A timed run counts recorded pad reads starting at field control. Loading time and time at Home do not count.

The game creates a fresh directory under the active profile's `Developer/Recordings` for every run. It switches the save root to that run, disables arrival autosaves and restores the original root, seed, invincibility and game options during teardown. Lab progress is disposable. Native plugins still run with their usual process privileges.

## Replay controls

Select **Replays**, the desired run, then **Play recording**. The list shows the newest first. Hold Select (Share on some controllers) before pressing the indicated controller button.

| Action | Keyboard | Controller |
| --- | --- | --- |
| Pause or resume playback | F6 | Select + bottom face button |
| Advance one game tick while paused | F7 | Select + left face button |
| Stop recording or playback and return | F8 | Select + Start |

Keep `actions.dcl` and `session.json` together. To try a previous command-line recording, copy the folder containing both into `Developer/Recordings`. Use matching game versions, input settings and mods. Home uses the active settings and mounts. It does not apply another user's configuration. Each playback gets a separate save directory under `Developer/Playback`.

The stream records game inputs. It checks position, stage, wave and enemy count every 60 field updates. Home recordings also store the expected input count to detect early EOF. A matching replay does not verify every item, animation or draw call. A failed checkpoint returns to the tools with a divergence message. Command-line runs retain their automation exit codes.

## Inspect and measure

- **Asset browser** lists mounted base files and GeoraMod content. Enter a directory, use left or right for six-row pages and go back to restore the previous selection. Select a file to inspect its source and byte count. Open a PNG to see a thumbnail, with the base version alongside an override. This shows mount priority. Use GeoraMod's Uploaded textures page to verify actual uploads.
- **Event tracing** captures the last 512 gameplay and actor events together. Turn capture on before launching the lab or a campaign. Return to inspect each group newest first. The number on the left is the gameplay tick. The report contains the full event payload.
- **Profiler** keeps the latest 1,800 measured dungeon and town ticks. Frame work measures elapsed time from frame begin through frame end, including waits and loading work inside that span. Tick interval measures the gap between successive starts within a mode. The first interval after a mode boundary is zero and excluded from percentiles. These are game-thread timings. GPU execution time requires a separate GPU profiler.
- **Export report** writes a local JSON file under `Developer/Reports` with event records, the summary and chronological pairs of frame work and tick interval in milliseconds. Turning Developer Mode off clears the in-memory histories. Recordings and exported reports stay on disk.

## Verification

Use a separate Windows stage and a disposable converted archive with its sibling data.json on the same volume.

~~~powershell
python.exe -B tools/pc-build/test_developer.py --build $stage --data $data
~~~

The replay exercises capture, playback, checkpoint movement, truncated input, report export, asset browsing and Home navigation. The native `DeveloperMode.*` checks cover capture bounds, session cleanup and replay control.
