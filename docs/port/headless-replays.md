# Headless replay timing

See [Native 60 Hz verification](native60-verification.md) for fast probes, parallel smoke tests and failed-case retries.

`--headless` advances the logic clock without waiting for wall time. It also advances the complete
sound mixer from those same ticks, without opening a playback device. Voice sample levels,
stream completion and MIDI status therefore describe the same audio position at the same game tick
in every replay. This matters because event scripts use voice levels for facial animation and
stream status for waits.

Interactive runs retain device-driven audio. Setting `DC2_AUDIO_WAV` records a headless replay's
mixed sound through the existing tick-driven WAV capture; only that capture advances the mixer.
`DC2_AUDIO=off` suppresses output while headless audio state still advances for game logic.

Compare captures made with the same binary, input script, frame limit and configuration, using a
fresh save directory for every run. Mixer ownership affects voice-driven poses and expressions; device-clock and tick-clock captures
are not interchangeable. Debug-event input fixtures require `game.debug_mode=true` explicitly in
the fresh replay config; ordinary boot/title/costume fixtures use the default-off configuration.

## Menu and character lifetimes

The MenuReplay CTests require current published data through the DC2_DATA process environment.
They create fresh saves, retain their binary hash and input command, and require completed lifecycle
transitions with live replacement models before accepting the final rendered capture. The cases reopen
Georama, switch party members in town and dungeons, cycle all four playable forms through quick change,
transform through the monster badge menu, equip a weapon whose stance reloads Max's body, and view an equipped weapon
before backing out of the dungeon menu. Every case fails when a character drops out of the scene unreleased, an
equipped part is left unattached, or a character part fails to load because its body retired. Missing data reports
a skip rather than a successful replay.

~~~sh
ctest --test-dir game/build/windows-x64-tests -R '^MenuReplay[.]' --output-on-failure
~~~

Debug jumps enable the retail debug controls. The dungeon quick-change fixture uses the existing
chord of all four shoulder buttons with R3 for its first Ridepod change, disabling the debug mode so subsequent R3 presses
exercise normal Ridepod and monster transformations. Completion assertions verify the loaded character
sequence, including every return to a human, instead of treating an accepted input or a zero exit as proof.
The native ownership contracts and issue-specific findings are in [the memory safety ledger](memory_safety.md).

## Headless AI playtests on Windows

Run from the checkout after building with `tools/pc-build/build_windows_native.ps1`. For a bounded smoke test use

~~~powershell
$exe = (Resolve-Path ../windows-native-build/darkchronicle-raster-build.exe).Path
$data = Join-Path $env:LOCALAPPDATA chronicletwo/data
$run = Join-Path (Split-Path $exe) ai-runs
& $exe --ai-playtest --timescale=4.0 --no-present --run-dir $run --data $data --frames 14401
~~~

Omit --frames to run until quit or failure. The built-in driver follows a fresh-profile route through costume selection and attempts combat. It changes direction for prolonged still images. It cannot plan a dungeon route. At 14,400 sampled frames or later, a default run with no monster defeats reports progress_not_observed. A clean exit with a death and no floor clear reports death_without_clear. Check the progress object for floor entries, monster defeats, deaths and clears independently of the process exit code. Use --input FILE to replay a pad 1 script. AI mode rejects device inputs, scene jumps, invincibility, free items and event shortcuts. The player has no source editing or repair interface.

--no-present uses offscreen Vulkan rendering so the controller can still see the game. A working GPU is required. --ai-playtest implies this option and uses a fresh profile under playtests/<pid>-<timestamp> within the run directory. Default window size is 640x480 and the default dungeon seed is 1234. The time multiplier accepts 1 through 16 and defaults to 1. It paces unbounded clock pumps without changing game or audio tick durations. Loading, GPU throughput and model latency can reduce achieved speed.

### Local vision controller

Start a local vision model with a chat completions endpoint on 127.0.0.1, then run

~~~powershell
python.exe tools/pc-build/ai_playtest.py $exe --run-dir $run --data $data --model YOUR_LOCAL_MODEL_ID --port 1234 --frames 14401
~~~

The helper launches --vision-pad. Every 30 frames the worker publishes screen.png followed by a frame marker and pauses for up to 90 seconds. The helper sends the image and recent pad actions to the local endpoint, then atomically publishes <frame>.pad containing one input-script state without a frame number. A custom controller can use the same protocol. A script or controller failure is a setup error. Gameplay difficulty never enables developer commands.

### Incident evidence

Keep the entire run directory. actions.input contains the pad history. A supervisor records run.json on normal completion or setup failure. An abnormal exit or three minutes without frame progress generates incident.dc2repro. Near-white and near-black captures sampled every 60 frames for at least 600 frames save white.png or black.png and flag the run for review. observations.tsv logs static and blank samples, including town transition and fade state when available. A failed final screenshot returns 7 and records capture_error. Replays use a fresh screenshot path. The local vision helper records model classifications and repeated-image counts in vision.tsv. Only the controller action reaches the native pad parser. The detector cannot see failures confined to visible presentation. Crash bundles are under saves/crashes. Reports contain sampled progress, which can lag the last frame. Unbounded replays stop 300 frames after the last sample or at frame 600, whichever is later.

~~~powershell
python.exe tools/pc-build/ai_playtest.py $exe --run-dir $run --data $data --replay $incident
python.exe tools/pc-build/test_ai_playtest.py $exe --data $data
~~~

Set $incident to the incident.dc2repro path. Use the same assets and environment. Add --candidate PATH to compare a trusted, separately built executable against a reproduced non-synthetic incident. The comparison checks the outcome and approximate frame, then requires a clean candidate run through the last expected sample. It cannot establish root cause or progression integrity. comparison.json keeps verified false pending regression and gameplay review. The helper does not generate, install or promote Wasm or C++ patches.

### Fresh-profile regression runs

~~~powershell
python.exe -B tools/pc-build/test_playtest_scenes.py --exe $exe --data $data --output $run --seed 1234
python.exe -B tools/pc-build/test_back_floor_matrix.py --data $data --only 0:1 1:1 2:1 3:1 4:1 5:1 6:1 --jobs 1
python.exe -B tools/timing_replay.py --exe $exe --data $data --strict-camera --output "$run/timing" --jobs 2 --timeout 240
~~~

The scene runner checks two consecutive clear fade samples with player control in Veniccio after leaving Luna Lab both with and without skipping the cutscene, all five Georama starts, and confirmed combat. Review the Continue, sale and crafting captures for an empty save list, 310 Gilda and three Turkey items. These three checks automate capture and process health only. The developer fixtures run separately from the restricted AI profiles. Pass another seed for a second scene run. Omit --only to exercise all numbered floors. Use a new timing output directory each time.

The timing suite rejects script and initial placement errors in the log. The unscored Spheda shot must settle within five world units and four simulation fields of the authored run. Scored shots stop at the cup trigger. Combat reports peak position separation both through stagger recovery and across the entire replay so later AI movement can be investigated separately.
