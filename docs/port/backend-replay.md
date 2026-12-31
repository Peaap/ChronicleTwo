# Windows backend checks

Run from the project root in PowerShell. Set `$exe` and `$previous` to
staged Windows game executables, `$tests` to the matching test executable,
`$data` to the data prefix without .zip, and `$out` to an output directory
outside the source tree and live profile. Use matching scripts, DLLs, data
and pack order. Use a disposable directory of save fixtures for `$slotCopies` and an isolated directory containing data.zip and the GeoraMod folder for `$disposablePacks`. These paths are local. Do not publish saves or game files.

~~~powershell
python -B tools/test_backend_replay.py
python -B tools/backend_suites.py $tests --data $data --out $out --fixtures $slotCopies --pack-copy $disposablePacks
python -B tools/backend_replay.py $exe --data $data --out $out --baseline $previous --cases combat weapon60 hold dense boss later town
python -B tools/backend_replay.py $exe --data $data --out $out --mode zones --cases dense
python -B tools/backend_replay.py $exe --data $data --out $out --mode bench --serial-baseline --repeat 2 --cases dense combat
~~~

Every invocation creates a new results directory and writes `summary.json`.
Each replay records the command, build hash, seed, DC2 flags, fixed input,
log and, for fixed-frame runs, a PNG. Profiles and temporary files belong to
that run. Executables run below normal priority with headless offscreen
rendering and scripted input. Retain failures for diagnosis. No live profile
or controller is needed.

## Choosing a gate

- `verify` compares the final PNG bytes, gameplay CSV rows without their
  timestamps, actor identity by slot and lifetime, player and enemy traces,
  hit and recovery logs and extension warnings. Only compare images on the
  same graphics configuration. The two weapon fixtures use IDs 20 and 60.
  Held attack input alone does not prove the charged state was reached.
  Town uses the town walk trace. Event 21020 does not emit normal combat HP.
  Missing required evidence, script errors and changes return nonzero.
- Use `--reference path/to/summary.json` instead of launching a second
  build to reuse the candidate from a successful verification run with the
  same seed. Review the reference first. A single run without a comparison
  source captures evidence but cannot establish parity with a previous build.
- `zones` runs four measured seconds. Use inclusive CPU times to find the
  costly path. Parent times include their children. Other-thread time sums
  work across workers, so it is not elapsed time. Timing overhead is higher
  in this mode. Use the per-tick benchmark for decisions.
- `bench` disables the verbose per-actor combat dump. It reports median,
  nearest-rank p95, maximum and number over 16.67 ms. Update runs from
  the previous wait to the start of mgEndFrame, including draw recording.
  Busy includes subsequent device work before the next wait. Neither
  statistic is isolated GPU time. Samples begin after scene warmup so
  counts can differ between launches. The raw samples remain in run.log.
  `--max-p95 16.67` fails if any candidate update p95 exceeds that limit.
  `--serial-baseline` turns off monster shadow batching for the comparison
  process. Use `--workers 0` to exercise the entire compute pool inline.
  Pairs alternate order. Avoid competing builds while measuring.
- `backend_suites.py` groups native tests for jobs, memory, combat, monsters,
  dungeons, animation, inventory, saves, rendering and NPC/script behavior.
  Additional suites cover input, assets, campaign, effects, world, timing
  and presentation. Presentation tests choose their own render thread
  mode so that async delivery and restart behavior are exercised.
  Select groups with `--suites memory jobs`. Pass `--fixtures` a test save
  directory to run against a copy and check file hashes after every group.
  An empty suite, a failure or an unexpected skip fails the command.
  The off-camera ray scene test may skip on raster builds. Its name is
  still reported. NPC coverage exercises the script bridge and fixtures,
  not a full campaign playthrough.

## Runtime ownership

The monster shadow pass snapshots matrices, projection, draw state and
skin palettes on the game thread. It retains immutable face meshes while
building geometry. Batches drain after 96 visuals, with the tail drained
before leaving the pass. Batches below 32 use inline geometry. This is a
scratch limit, not an actor cap. Workers only write their assigned
vertex/index arrays. The caller joins the workers and submits volumes in
original order under the same camera and render target. No worker calls
the scene, scripting engine or Vulkan. Set `DC2_PARALLEL_SHADOWS=0`
to restore immediate construction. Main-thread AI, collision resolution,
event delivery and simulation cadence remain ordered.
