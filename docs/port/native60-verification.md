# Native 60 Hz verification on windows-native

Use the smallest test that exercises the change. Commands below run in PowerShell from the checkout.

Build and stage the native executable and sequence modules before running the audit. The audit inventories staged modules and host bindings. Timing tests exercise actual gameplay at authored and native cadence. Neither check establishes visual equivalence.

~~~powershell
./tools/pc-build/build_windows_native.ps1
python -B tools/sequences/audit.py ../windows-native-build/scripts "$env:TEMP/ct-sequence-audit.json"
python -B tools/test_timing_replay.py
$game = @('--exe','../windows-native-build/darkchronicle-raster-build.exe','--data',"$env:LOCALAPPDATA/chronicletwo/data.zip",'--jobs','2')
python -B tools/timing_replay.py @game --smoke --strict-camera --output "$env:TEMP/ct-smoke"
python -B tools/timing_replay.py @game --failed-from "$env:TEMP/ct-smoke/report.json" --output "$env:TEMP/ct-retry"
python -B tools/campaign_timing.py @game --story --sync-input --strict-duration --output "$env:TEMP/ct-story"
~~~

Each case uses a temporary profile with interpolation and autosave off. Use separate output directories. Retries report only repeated cases. Pass the same flags such as --stats when retrying. Workers run separate cases, keeping each pair sequential. Replay jobs default to one in timing_replay.py. Two workers took about 33 seconds for the eight smoke cases versus 64 seconds observed serially across development builds. Running several suites simultaneously competes for GPU time. Enable --script-trace only for a selected case or event. Command traces record requests, while hit traces establish contact.

## Cinematic verification

Use --strict-camera for the opening. It checks the shared eye and target samples against a 0.1 world unit threshold, and cut timing within one 60 Hz tick. The opening went from 101 mismatches to zero across 599 shared samples. Maximum error was 0.00832 world units. Cut times and cut poses matched exactly. There were 795 consecutive moving camera triplets in native playback. Combat damage remained 41 in both modes and the charged attack replay passed.

For story comparisons, --sync-input submits each edge one native tick or two authored ticks early. The host reads the previously completed field, so this delivers the button change on the same simulation deadline. Without this option the same input file can move a dialogue advance by one tick, changing which update consumes it. Keep both runs when diagnosing input. The --strict-duration limit remains one tick in either mode.

| Event | Earlier maximum | Updated, original input schedule | Updated, synchronized input |
| --- | ---: | ---: | ---: |
| 11030 | 2 | 3 | 1 |
| 12040 (Flotsam chase) | 4 | 2 | 1 |
| 13440 | 6 | 2 | 1 |
| 14000 | 1 | 1 | 1 |
| 15000 | 2 | 1 | 1 |
| 16120 | 5 | 2 | 1 |
| 17160 | 2 | 2 | 1 |
| 18080 | 2 | 2 | 1 |
| 16000 (Ixion) | 51 | 1 | 0 |

Values are maximum differences in duration between successive camera sections in 60 Hz ticks. Earlier runs used the original input schedule. The default schedule still fails six of the eight standard cases at the strict limit. Duration checks do not establish pose equivalence at every tick.

Additional synchronized cases 11081 (Linda defeat), 11082 (escape through the Palm Brinks shop handoff) and 12020 (train boarding) each stayed within one tick. Event 11082 requested the map change at tick 1122 in both modes. The first corridor cut landed at 1129 native and 1130 authored. During the jump the Ridepod pose at authored tick 646 matched the neighboring native sample at 647 visually. These were offscreen spot checks. The web interaction needs a separate dungeon playthrough.

~~~powershell
python -B tools/campaign_timing.py @game --story --sync-input --strict-duration --event 11081 --event 11082 --event 12020 --event 16000 --output "$env:TEMP/ct-extra"
~~~

The 24 boss startup checks cover scene startup and cues only. Full fights and the complete campaign remain outside this sample.
