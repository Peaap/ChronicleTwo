"""Single-process Windows scene residency test. Requires psutil."""
import argparse
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import threading
import psutil


MIB = 1024 * 1024
# Exact per-phase accounting for a fixed replay. Handle count and private
# commit also include the driver, the OS allocator and background threads.
LIMITS = dict.fromkeys(("owners", "active", "roots", "leases", "metadata", "reserved",
                        "peaks", "mapped", "mappings", "textures", "images"), 0)
LIMITS.update(handles=4, private=96*MIB)
STAGES = (("dungeon", 2, 1, 4), ("town", 1, 0, -1))


def assess(rows, rounds, warmup):
    """Reject broken routes and compare like-for-like checkpoints."""
    if not 0 <= warmup <= rounds - 3 or len(rows) != rounds * 4:
        raise ValueError("Need four checkpoints per round and three measured rounds")
    checks = {}
    failures = []
    for index, row in enumerate(rows):
        scene, loop, map_id, floor = STAGES[index // 2 % 2]
        phase = ("play", "exit")[index % 2]
        actual = tuple(row[key] for key in ("visit", "loop", "map", "floor", "phase"))
        if actual != (index // 2 + 1, loop, map_id, floor, phase):
            raise ValueError(f"Invalid route at sample {index + 1} {actual}")
        if row["over_budget"]:
            failures.append(f"{scene} {phase} visit {row['visit']} exceeded arena capacity")
        if index >= warmup * 4:
            checks.setdefault(f"{scene}-{phase}", []).append(row)

    report = {}
    for label, samples in checks.items():
        metrics = {}
        for key in (*LIMITS, "rss", "startup_peak", "scene_peak"):
            values = [sample[key] for sample in samples]
            growth = max(values) - values[0]
            metrics[key] = dict(first=values[0], last=values[-1], high=max(values),
                                growth=growth, limit=LIMITS.get(key))
            if key in LIMITS and growth > LIMITS[key]:
                failures.append(f"{label} {key} grew by {growth}, limit {LIMITS[key]}")
        # Long runs should settle even if the allocator committed large chunks early.
        # Compare blocks of three visits to ignore a single delayed driver release.
        if len(samples) >= 10:
            tail = [sample["private"] for sample in samples[-10:]]
            drift = median(tail[-3:]) - median(tail[:3])
            metrics["private"].update(tail_drift=drift, tail_limit=8 * MIB)
            if drift > 8 * MIB:
                failures.append(f"{label} private commit still growing by {drift} bytes")
        report[label] = metrics
    return dict(rounds=rounds, warmup=warmup, checkpoints=report, failures=failures)


def verify(root, rows, rounds, warmup):
    report = assess(rows, rounds, warmup)
    (root / "summary.json").write_text(json.dumps(report, indent=2), encoding="utf8")
    for name, metrics in report["checkpoints"].items():
        print(name, "private MiB change",
              round((metrics["private"]["last"] - metrics["private"]["first"]) / MIB, 2),
              "peak increase", round(metrics["private"]["growth"] / MIB, 2))
    if report["failures"]:
        raise SystemExit("\n".join(report["failures"]))
    print("Bounded growth checks passed")


def run(exe, data, out, rounds, timeout):
    out.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="cycles-", dir=out.resolve()))
    print(root, flush=True)
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("DC2_", "KZ_", "GTEST_"))}
    for name in ("APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "saves"):
        folder = root / name
        folder.mkdir()
        if name != "saves":
            env[name] = str(folder)
    env.update(DC2_NATIVE_60="1", DC2_ASYNC_READS="1", DC2_TIMING_REPLAY="memory-loop",
               DC2_MEMORY_ROUNDS=str(rounds), SDL_AUDIO_DRIVER="dummy", DC2_RENDER_SCALE="0.75")
    config = dict(game=dict(autosave=False, skip_intro=True, dialogue_auto_advance=True),
                  video=dict(interpolation=False, vsync=False))
    (root / "config.json").write_text(json.dumps(config), encoding="utf8")
    (root / "controls.input").write_text("1\n")
    command = [str(exe), "--data", str(data), "--run-dir", str(root), "--save", str(root / "saves"),
               "--headless", "--offscreen", "--window", "640x360", "--jump", "dungeon:1:4",
               "--fast-load", "--skip-events", "--seed", "1234", "--frames", str(1500 * rounds),
               "--input", str(root / "controls.input"), "--invincible"]
    rows = []
    # The CRT can interleave stdout with a marker written to stderr.
    flags = subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS
    with (root / "stdout.log").open("wb") as output, subprocess.Popen(
        command, cwd=exe.parent, env=env, stdout=output, stderr=subprocess.PIPE, creationflags=flags
    ) as proc:
        process = psutil.Process(proc.pid)
        timer = threading.Timer(timeout, proc.kill)
        timer.start()
        try:
            with (root / "run.log").open("wb") as log:
                for line in proc.stderr:
                    log.write(line)
                    if not line.startswith(b"memory-loop "):
                        continue
                    log.flush()
                    row = {}
                    for token in line.decode().split()[1:]:
                        key, value = token.split("=", 1)
                        row[key] = value if key == "phase" else int(value)
                    mem = process.memory_info()
                    row.update(private=mem.private, rss=mem.rss, handles=process.num_handles())
                    rows.append(row)
                    print(row["visit"], row["phase"], row["map"], row["floor"], row["owners"],
                          row["active"], row["leases"], row["metadata"], round(mem.private / MIB, 1), flush=True)
            proc.wait(timeout=10)
        finally:
            if proc.poll() is None:
                proc.kill()
            timer.cancel()
    data = dict(command=command, exit=proc.returncode, rows=rows)
    (root / "samples.json").write_text(json.dumps(data, indent=2), encoding="utf8")
    if proc.returncode or len(rows) != rounds * 4:
        raise SystemExit(f"Invalid cycle run {proc.returncode}, {len(rows)} samples")
    return root, rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--data", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--rounds", type=int, default=12)
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--warmup", type=int, default=6)
    args = parser.parse_args()
    if not 3 <= args.rounds <= 100 or not 0 <= args.warmup <= args.rounds - 3 or args.timeout <= 0:
        parser.error("Use 3 to 100 rounds, at least three after warm-up, and a positive timeout")
    root, rows = run(args.exe.resolve(strict=True), args.data.resolve(), args.out, args.rounds, args.timeout)
    verify(root, rows, args.rounds, args.warmup)
