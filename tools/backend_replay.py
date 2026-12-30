"""Run isolated, deterministic Windows replays and compare gameplay independently of cost."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import statistics
import subprocess
import tempfile

COMBAT = "8 l1\n14 l1 cross\n18 l1\n48 l1 cross\n52 l1\n90 l1\n105\n118 210 128 128 128\n150 255 128 128 128\n186 128 128 128 128\n"
CASES = {
    "combat": ("dungeon:3:1", 240, COMBAT),
    "weapon60": ("dungeon:3:1", 240, COMBAT),
    "hold": ("dungeon:3:1", 420, "10 l1\n20 l1 cross\n185 l1\n214\n"),
    "dense": ("dungeon:3:1", 460, COMBAT),
    "later": ("dungeon:5:2", 500, COMBAT),
    "boss": ("event:21020", 600, COMBAT),
    "town": ("town:10", 400, "30 128 58 128 128\n130\n"),
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def stats(samples):
    ordered = sorted(samples)
    if not ordered:
        raise ValueError("No measured ticks")
    return dict(n=len(ordered), median=statistics.median(ordered),
                p95=ordered[math.ceil(len(ordered)*.95)-1], maximum=max(ordered),
                over_budget=sum(x > 1000/60 for x in ordered))


def traces(lines):
    actors, hits, warnings, generations = [], [], [], {}
    for line in lines:
        if line.startswith("ai "):
            row = line.split()
            if len(row) != 15:
                raise ValueError("Incomplete AI trace")
            # A process-local generation value is not a persistent actor ID.
            row[3] = generations.setdefault((row[2], row[3]), len(generations))
            actors.append(row)
        elif line.startswith(("timing player ", "timing town_walk ", "timing enemy ", "timing hit ", "timing attack ",
                              "timing kill ", "timing recovery ")):
            hits.append(line)
        elif "illegal function call ext " in line:
            warnings.append(line.split("illegal function call ext ")[-1])
        elif re.search("stack traceback|attempt to call|script error|assertion failed", line, re.I):
            raise ValueError(line[:180])
    return actors, hits, warnings


def capture(exe, case, data, folder, mode, seed, workers, serial):
    target, frames, controls = CASES[case]
    folder.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("DC2_", "KZ_", "GTEST_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        d = folder / key
        d.mkdir()
        env[key] = str(d)
    (folder / "saves").mkdir()
    env.update(DC2_TIMING_REPLAY="combat", DC2_NATIVE_60="1", DC2_ASYNC_READS="1", SDL_AUDIO_DRIVER="dummy",
               DC2_RENDER_SCALE="0.75", DC2_TEST_WEAPON="60" if case == "weapon60" else "20")
    if serial:
        env["DC2_PARALLEL_SHADOWS"] = "0"
    if mode != "verify":
        env["DC2_PERF_QUIET_REPLAY"] = "1"
    if case == "town":
        env["DC2_TIMING_REPLAY"] = "town-walk"
    if workers is not None:
        env["DC2_JOB_WORKERS"] = str(workers)
    if case == "dense":
        env["DC2_PERF_ROSTER_STRESS"] = "1"
    if mode == "verify":
        env.update(DC2_TRACE_AI="1", DC2_GAMEPLAY_STATS="1")
    elif mode == "zones":
        env["DC2_PERF_ZONES"] = "1"
    else:
        env["DC2_PERF_TICKS"] = "1"
    controls_file = folder / "controls.input"
    controls_file.write_text(controls, encoding="ascii")
    png = folder / "final.png"
    command = [str(exe), "--data", str(data), "--run-dir", str(folder), "--save", str(folder/"saves"),
               "--headless", "--offscreen", "--window", "640x360", "--jump", target,
               "--fast-load", "--skip-events", "--seed", str(seed), "--frames",
               str(2400 if mode == "zones" else frames), "--perf-seconds", "4" if mode == "zones" else "120",
               "--input", str(controls_file), "--input-fields", "--invincible", "--screenshot", str(png)]
    meta = dict(command=command, env={k:v for k,v in env.items() if k.startswith("DC2_")},
                executable=digest(exe.read_bytes()))
    (folder/"run.json").write_text(json.dumps(meta, indent=2), encoding="utf8")
    log = folder/"run.log"
    with log.open("wb") as out:
        subprocess.run(command, cwd=exe.parent, env=env, stdout=out, stderr=subprocess.STDOUT,
                       check=True, timeout=150, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)
                       | getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0))
    text = log.read_text(encoding="utf8", errors="replace")
    actors, hits, warnings = traces(text.splitlines())
    if case == "dense" and not re.search(r"perf roster framed: framed=33 total=33\b", text):
        raise ValueError("Dense scene did not frame the full 33-monster roster")
    if mode == "zones":
        zones = [line for line in text.splitlines() if line.startswith("perf zone ")]
        if not zones or "perf total " not in text:
            raise ValueError("Missing zone report")
        return dict(zones=zones)
    if not png.is_file() or png.stat().st_size < 100:
        raise ValueError("Missing final capture")
    if mode == "bench":
        samples = re.findall(r"^perf tick (\d+) update ([\d.]+) busy ([\d.]+)", text, re.M)
        if len(samples) < 30 or any(int(row[0]) != i for i,row in enumerate(samples, 1)):
            raise ValueError("Missing or incomplete per-tick telemetry")
        return dict(update=stats([float(row[1]) for row in samples]),
                    busy=stats([float(row[2]) for row in samples]))
    events = []
    for path in sorted(folder.rglob("*.csv")):
        with path.open(encoding="utf8", newline="") as stream:
            events.extend(list(row.values())[1:] for row in csv.DictReader(stream))
    if case == "town" and not hits:
        raise ValueError("Missing town walk trace")
    if case != "town" and (not actors or not events):
        raise ValueError("Missing gameplay evidence")
    if case == "dense" and len({r[2] for r in actors}) < 33:
        raise ValueError("Dense roster did not activate")
    def signature(rows):
        return [len(rows), digest(json.dumps(rows).encode())]
    return dict(actors=signature(actors), combat=signature(hits), events=signature(events),
                image=digest(png.read_bytes()), extensions=warnings)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", type=Path)
    comparison = parser.add_mutually_exclusive_group()
    comparison.add_argument("--baseline", type=Path)
    comparison.add_argument("--reference", type=Path, help="reuse a successful verify summary as a golden run")
    comparison.add_argument("--serial-baseline", action="store_true", help="same binary with shadow batching disabled")
    parser.add_argument("--data", type=Path, required=True, help="game data prefix without .zip")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--mode", choices=("verify","bench","zones"), default="verify")
    parser.add_argument("--cases", nargs="+", choices=CASES, default=["combat","dense"])
    parser.add_argument("--seed", type=int, default=1234)
    parser.add_argument("--workers", type=int, choices=range(8))
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--max-p95", type=float, help="candidate update budget in ms")
    args = parser.parse_args()
    if args.repeat < 1 or (args.max_p95 is not None and args.mode != "bench"):
        parser.error("Check repeat count and benchmark mode")
    golden = {}
    if args.reference:
        saved = json.loads(args.reference.read_bytes())
        if args.mode != "verify" or saved.get("mode") != "verify" or saved.get("failures") != [] or saved.get("seed") != args.seed:
            parser.error("Expected a passing verify summary at the same seed")
        for case in args.cases:
            golden[case] = saved["runs"].get(case+"-0-candidate")
            if not golden[case]:
                parser.error(f"Reference lacks {case}")
    args.out.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix=args.mode+"-", dir=args.out.resolve()))
    print(root, flush=True)
    builds = [("candidate",args.candidate.resolve(strict=True))]
    if args.baseline:
        builds.insert(0, ("baseline", args.baseline.resolve(strict=True)))
    runs, failures = {}, []
    if args.serial_baseline:
        builds.insert(0, ("baseline", args.candidate.resolve(strict=True)))
    for case in dict.fromkeys(args.cases):
        reference = golden.get(case)
        for i in range(args.repeat):
            for label, exe in (builds if i%2 == 0 else builds[::-1]):
                name = f"{case}-{i}-{label}"
                try:
                    result = capture(exe, case, args.data.resolve(), root/name, args.mode, args.seed, args.workers,
                                     args.serial_baseline and label == "baseline")
                    runs[name] = result
                    if args.mode == "verify":
                        if reference is None:
                            reference = result
                        changed = [k for k in result if result[k] != reference[k]]
                        if changed:
                            failures.append([name, changed])
                    if label == "candidate" and args.max_p95 is not None and result["update"]["p95"] > args.max_p95:
                        failures.append([name, "update p95 exceeded"])
                    print(name, result.get("update",result.get("zones",["captured"])[:1]), flush=True)
                except (ValueError, OSError, subprocess.SubprocessError) as error:
                    failures.append([name, str(error)])
                    print(name, error, flush=True)
                (root/"summary.json").write_text(json.dumps(dict(mode=args.mode, seed=args.seed, runs=runs, failures=failures), indent=2), encoding="utf8")
    if failures:
        raise SystemExit(str(failures))


if __name__ == "__main__":
    main()
