# Phase 20 scene memory

## What changed

Dungeon controllers used to be individually allocated on every entry.
Kazarov keys each monster slot's mapping by the address of its arena.
Recreating the controller at different addresses therefore allocated fresh
sets of mappings. Arena bookkeeping also kept records for dead owners.

The dungeon now constructs its controller in a reusable optional. Exiting
destroys the controller and its members. Entering constructs a fresh one at
the same address, so the backing slots can reuse their mappings. The
borrowed-controller case still leaves a separate active controller alone.

The arena registry drops the owner, leases, auxiliary vectors and peak
record on teardown. Generation, lease and metadata identities now come
from process-wide counters under the registry lock. Reconstructing a slot
at a familiar address cannot validate a previous lifetime. Peak lookup is
keyed by owner instead of scanning every historical peak. A normal stack
rewind still retains its high water mark.

## Repeatable Windows test

Run from the repository root with Python and psutil installed. Supply a
staged test executable with its runtime files and a game data path.

```powershell
python -B tools/scene_memory.py $testExe --data $data --out $results --rounds 30 --warmup 6
python -B tools/test_scene_memory.py
```

Each run uses a new temporary profile under the output directory with
autosaves disabled, scripted input, dummy audio, native 60 Hz, asynchronous
reads, seed 1234 and offscreen rendering. The diagnostic route requires
a headless frame-limited replay with input, the memory-loop scenario and
the explicit dungeon jump. It never attaches to a running game.

One process alternates dungeon 1 floor 4 with town map 0. It samples after
30 consecutive controllable fields and again after mode teardown. The
route uses the dungeon exit handler and explicit destination requests.
It exercises the load and cleanup paths without walking through doors.
The last exit ends the process. The harness records stderr in run.log,
stdout in stdout.log, the command and ordered samples in samples.json,
and measured bounds in summary.json. A failed run exits nonzero.

## Reading the measurements

- Compare each of the four checkpoints only with the same checkpoint
  on later rounds. Reject incomplete or reordered runs.
- After warm-up, owners, live bindings, logical root bytes, leases,
  metadata, reserved vector bytes, peak records, unique live mappings,
  mapped payload bytes, texture records and image associations must
  stay at or below the first measured value for that checkpoint.
- Per-binding high waters are grouped by whether the owner still has
  its original startup generation. New or renewed bindings form the
  scene group. Peaks cover the current binding since setup and include
  nested views. Never add them to the unique mapped payload. Any observed
  peak over its arena capacity fails, including during warm-up.
- Process private bytes and handles are sampled from Windows as markers
  arrive. Allow 96 MiB of transient commit growth and four additional
  handles. With ten or more measured rounds, also compare the median
  of the first three and last three samples within the last ten rounds.
  More than 8 MiB of retained private growth fails. These are regression
  budgets for this workload. RSS is recorded separately.
- Mapped bytes cover unique writable regions reachable from live arena
  bindings. Retired mappings, unbound caches, drivers and other allocations
  may still affect process commit. Image counts do not measure VRAM.

## Isolated results

In the original 12-round run, dungeon owner records climbed from 383
on round 2 to 1,250 on round 12. Peak records rose from 121 to 340.
Reserved lease and metadata vector capacity grew from 5,633,856 to
9,055,680 bytes. The live dungeon arena count stayed at 66.

The updated build completed 30 rounds in one process. The first six
warmed caches. The next 24 produced these stable counts.

| Checkpoint | Owners | Live arenas | Mapped bytes | Texture images | Private change | Last ten drift |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Dungeon play | 84 | 66 | 121,206,640 | 139 | +40.52 MiB | +68 KiB |
| Dungeon exit | 60 | 42 | 116,542,512 | 139 | +40.52 MiB | +68 KiB |
| Town play | 61 | 39 | 119,163,952 | 129 | +40.72 MiB | +336 KiB |
| Town exit | 61 | 39 | 119,163,952 | 129 | +40.72 MiB | +336 KiB |

Dungeon play held 5,228,480 bytes of vector capacity. Peak private
growth across the four checkpoints was 41.74 MiB. Handles peaked one
above the measured starting count. This bounds growth on the tested
route only. Other maps, long sessions and GPU allocations need separate
coverage.
