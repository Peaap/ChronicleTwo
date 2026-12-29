"""Exercise cutscene cameras and boss state on a disposable native 60 Hz save."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

from timing_replay import parse_trace, script_summary, transitions


# Combat boss entries with a destination in the PAL event table.
BOSS_EVENTS = (
    21010, 21020, 22030, 23020, 23030, 24010, 24020,
    25010, 25020, 25030, 26010, 26020, 26030, 26040, 26050, 27010,
    27020, 27030, 27040, 27050, 27060, 27070, 28010, 28020,
)

# In-engine scenes spanning the eight chapters, chosen from the PAL event table.
STORY_EVENTS = (11030, 12040, 13440, 14000, 15000, 16120, 17160, 18080)


def input_schedule(fields, lead=0):
    # Acknowledge dialogue, then exercise the normal action button throughout
    # the encounter. Give scripted pans time to finish between button edges.
    return "".join(f"{field - lead} {'cross' if field % 100 == 80 else 'circle'}\n{field + 5 - lead}\n"
                   for field in range(80, fields, 50))


def inspect_trace(trace):
    camera = list({row[0]: row for row in trace.get("camera", [])}.values())
    moving = sum(b[0] == a[0] + 1 and a[3:] != b[3:] for a, b in zip(camera, camera[1:]))
    invalid = sum(not all(math.isfinite(float(value)) for value in row[3:]) for row in camera)
    boss = {}
    for field, slot, enemy_id, program, life, x, y, z, frame in trace.get("boss", []):
        boss.setdefault((slot, enemy_id), []).append((field, program, int(life), x, y, z, frame))
    return {
        "ready": len(trace.get("ready", [])) == 1,
        "camera_fields": len(camera),
        "moving_camera_fields": moving,
        "invalid_camera_fields": invalid,
        "camera_cuts": len(trace.get("cut", [])),
        "cut_fields": trace.get("cut", []),
        "event_cues": [(field, int(cue)) for field, kind, cue, *_ in trace.get("cue", []) if kind == "event"],
        "sound_cues": [(field, *args) for field, kind, *args in trace.get("cue", []) if kind == "sound"],
        "boss_thresholds": trace.get("boss-threshold", []),
        "bosses": [
            {"slot": int(slot), "id": int(enemy_id), "samples": len(rows), "first_field": rows[0][0],
             "program_transitions": transitions(rows, 1),
             "health_range": [min(row[2] for row in rows), max(row[2] for row in rows)],
             "moving_fields": sum(b[0] == a[0] + 1 and a[3:6] != b[3:6] for a, b in zip(rows, rows[1:])),
             "animated_fields": sum(b[0] == a[0] + 1 and a[6] != b[6] for a, b in zip(rows, rows[1:]))}
            for (slot, enemy_id), rows in boss.items()
        ],
    }


def replay(event, args, native=True):
    errors = []
    log = args.output / f"event-{event}-{'native' if native else 'authored'}.log"
    with tempfile.TemporaryDirectory(prefix=f"dc2-campaign-{event}-") as directory:
        profile = Path(directory)
        (profile / "config.json").write_text(json.dumps({"video": {"interpolation": False},
                                                         "game": {"autosave": False}}), encoding="utf-8")
        schedule = profile / "campaign.input"
        # PumpHost samples the previous completed field. Submit the edge
        # for the tick that reaches the requested elapsed time in both modes.
        lead = (1 if native else 2) if args.sync_input else 0
        schedule.write_text(input_schedule(args.frames, lead), encoding="ascii")
        env = {key: value for key, value in os.environ.items() if not key.upper().startswith("DC2_")}
        env.update(DC2_NATIVE_60=str(int(native)), DC2_FIRST_FLOOR_60="0",
                   DC2_TIMING_REPLAY="campaign-griffon" if args.griffon_phases else "campaign")
        if args.script_trace:
            env["DC2_SCRIPT_TRACE"] = "1"
        cmd = [str(args.exe), "--offscreen", "--window", "640x360", "--jump", f"event:{event}",
               "--fast-load", "--invincible", "--run-dir", directory, "--data", str(args.data),
               "--input", str(schedule), "--input-fields", "--seed", "1234",
               "--frames", str(args.frames if native else args.frames // 2)]
        with log.open("wb") as out:
            try:
                run = subprocess.run(cmd, cwd=args.exe.parent, env=env, stdout=out, stderr=subprocess.STDOUT,
                                     timeout=args.timeout)
                if run.returncode:
                    errors.append(f"Game exited with status {run.returncode}")
            except subprocess.TimeoutExpired:
                errors.append("Replay timed out")
    trace = parse_trace(log)
    if args.script_trace:
        summary = script_summary(trace)
        log.with_suffix(".scripts.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf8")
        if not summary["modules"]:
            errors.append("Missing requested script diagnostic output")
    stats = inspect_trace(trace)
    if not stats["ready"] or stats["camera_fields"] < 2:
        errors.append("Event did not produce a camera trace")
    if stats["invalid_camera_fields"]:
        errors.append("Camera trace contains invalid positions")
    if event in BOSS_EVENTS and (not stats["bosses"] or not stats["event_cues"]):
        errors.append("Encounter did not produce both a boss and a scripted event cue")
    if args.story and not (stats["event_cues"] or stats["cut_fields"]):
        errors.append("Story scene did not start a scripted event or a camera sequence")
    if args.griffon_phases:
        phase_actors = [row for row in stats["bosses"] if row["id"] in (615, 616, 617)]
        if [row["id"] for row in sorted(phase_actors, key=lambda row: row["first_field"])] != [615, 616, 617]:
            errors.append("Griffon did not run all three phase actors in order")
        if ["615", "616"] != [boss for _, boss, _ in stats["boss_thresholds"]]:
            errors.append("Griffon health thresholds did not fire once per phase")
        stats["threshold_to_cue_fields"] = []
        for threshold, boss, _ in stats["boss_thresholds"]:
            transition = {"615": 500, "616": 501}[boss]
            cue = next((field for field, event in stats["event_cues"] if event == transition and field > threshold), None)
            delay = cue - threshold if cue is not None else None
            stats["threshold_to_cue_fields"].append(delay)
            if delay is None or delay > 4:
                errors.append(f"Griffon {boss} did not start its transition within four fields")
        if native and stats["moving_camera_fields"] < 8:
            errors.append("Griffon transition cameras did not move on successive native fields")
        if native and any(row["animated_fields"] < 8 for row in phase_actors):
            errors.append("A Griffon phase did not animate on successive native fields")
    return {"errors": errors, **stats}


def cut_sections(cuts):
    # A tracking script may set the same channel on every update. Its run of
    # setters represents one shot, independent of the number of samples.
    previous = {}
    shots = []
    for field, channel in cuts:
        if channel not in previous or field - previous[channel] > 2:
            shots.append((field, channel))
        previous[channel] = field
    return shots


def compare_story_stats(authored, native):
    # The same camera and audio cues must agree where both runs reached them.
    # Dialogue can place a later cue beyond the finite input schedule.
    for kind in ("event_cues", "sound_cues"):
        first, second = authored[kind], native[kind]
        if any(a[1:] != b[1:] for a, b in zip(first, second)):
            native["errors"].append(f"Story {kind.replace('_', ' ')} differ in order or identity")
    original_shots, native_shots = [cut_sections(run["cut_fields"]) for run in (authored, native)]
    if [channel for _, channel in original_shots] != [channel for _, channel in native_shots]:
        native["errors"].append("Story camera sections differ in order or identity")
    original_durations, native_durations = [
        [second[0] - first[0] for first, second in zip(shots, shots[1:])] for shots in (original_shots, native_shots)
    ]
    duration_error = max((abs(a - b) for a, b in zip(original_durations, native_durations)), default=0)
    if duration_error > 12:
        native["errors"].append("A camera section differed by more than 0.2 seconds")
    if native["moving_camera_fields"] < 8:
        native["errors"].append("Native playback did not produce successive moving camera fields")
    return {"errors": [*authored["errors"], *native["errors"]], "authored": authored, "native": native,
            "maximum_section_duration_error_fields": duration_error}


def compare_story(event, args):
    return compare_story_stats(replay(event, args, native=False), replay(event, args))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--event", type=int, action="append")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--griffon-phases", action="store_true", help="Compare Griffon's three phases at both cadences")
    mode.add_argument("--story", action="store_true", help="Compare in-engine story scenes at both cadences")
    parser.add_argument("--script-trace", action="store_true", help="Record native calls and coroutine resumes")
    parser.add_argument("--sync-input", action="store_true",
                        help="Schedule story button presses at equal elapsed replay times")
    parser.add_argument("--strict-duration", action="store_true", help="Fail story sections over one field apart")
    parser.add_argument("--frames", type=int)
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--timeout", type=int, default=120)
    args = parser.parse_args()
    if args.sync_input and not args.story:
        parser.error("--sync-input requires --story")
    if args.griffon_phases and args.event:
        parser.error("--griffon-phases uses event 27010")
    args.frames = args.frames or (9600 if args.griffon_phases else 3600 if args.story else 2700)
    args.exe, args.data, args.output = (path.resolve() for path in (args.exe, args.data, args.output))
    args.output.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        if args.griffon_phases:
            modes = {"authored": False, "native": True}
            report = dict(zip(modes, pool.map(lambda native: replay(27010, args, native), modes.values())))
            authored = [cue for _, cue in report["authored"]["event_cues"]]
            native = [cue for _, cue in report["native"]["event_cues"]]
            if authored != native:
                report["native"]["errors"].append("Griffon's scripted event cues differ in order or identity")
        else:
            events = dict.fromkeys(args.event or (STORY_EVENTS if args.story else BOSS_EVENTS))
            run = compare_story if args.story else replay
            report = dict(zip(events, pool.map(lambda event: run(event, args), events)))
    if args.strict_duration and args.story:
        for stats in report.values():
            if stats["maximum_section_duration_error_fields"] > 1:
                stats["errors"].append("Camera section duration differs by more than one simulation tick")
    (args.output / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    for event, stats in report.items():
        sample = stats["native"] if args.story else stats
        print(f"{event}: {sample['camera_fields']} camera fields, {len(sample['bosses'])} boss actors, "
              f"{len(stats['errors'])} errors")
    return int(any(stats["errors"] for stats in report.values()))


if __name__ == "__main__":
    raise SystemExit(main())
