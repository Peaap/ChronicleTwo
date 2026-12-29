"""Exercise real saved excursions twice per preset with diagnostics off/on."""
import argparse
import csv
import json
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent


def run(preset, stats):
    cmd = ["pwsh", "-NoProfile", "-File", str(HERE / "test_floor_snapshot.ps1"),
           "-Restart", "-Preset", preset, "-Seed", "1234"]
    if not stats:
        cmd.append("-NoStats")
    result = subprocess.run(cmd, text=True, stdout=subprocess.PIPE, timeout=180)
    print(result.stdout, flush=True)
    result.check_returncode()
    return Path(result.stdout.splitlines()[0])


def inspect_run(directory, preset, stats):
    if json.loads((directory / "balance.json").read_bytes())["preset"] != preset:
        raise RuntimeError(f"Unexpected preset in {directory}")
    for phase in ("save", "return", "verify"):
        lines = (directory / f"{phase}.log").read_text(encoding="utf-8-sig", errors="replace").splitlines()
        if f"floor-snapshot PASS {phase}" not in lines or any("floor-snapshot FAIL" in line for line in lines):
            raise RuntimeError(f"Incomplete {phase} in {directory}")
    root = directory / "saves"
    logs = list((root / "gameplay-stats").glob("*.csv"))
    if len(logs) != (3 if stats else 0):
        raise RuntimeError(f"Unexpected statistics file count in {root}")
    pickups = []
    for file in logs:
        with file.open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        if (not rows or rows[0]["event"] != "session_start" or rows[-1]["event"] != "session_end"
                or any(row["preset"] != preset for row in rows)):
            raise RuntimeError(f"Incomplete statistics in {file}")
        pickups.extend(float(row["amount"]) for row in rows if row["event"] == "weapon_abs")
    if stats and pickups != [3.0]:
        raise RuntimeError(f"Expected one 3 ABS reward, got {pickups}")
    slots = {}
    for file in (root / "saves").glob("*.json"):
        raw = file.read_bytes()
        data = json.loads(raw)
        snapshot = data["pc"]["progression"]["data"]["dungeonSnapshot"]
        key = "away" if snapshot.get("parent") else "returned"
        if key in slots:
            raise RuntimeError(f"Duplicate {key} slot in {root}")
        slots[key] = data
    if set(slots) != {"away", "returned"}:
        raise RuntimeError("Missing excursion or return")
    return slots


def differences(left, right, key=""):
    if isinstance(left, dict) and isinstance(right, dict):
        for k in sorted(left.keys() | right.keys()):
            if k not in left or k not in right:
                yield key + "/" + k
            else:
                yield from differences(left[k], right[k], key + "/" + k)
    elif left != right:
        yield key


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-log", type=Path, help="Recheck a previous eight-run transcript without launching")
    args = parser.parse_args()
    if args.check_log:
        paths = [Path(line) for line in args.check_log.read_text(encoding="utf-8-sig").splitlines()
                 if Path(line).name.startswith("roundtrip-")]
        if len(paths) != 8:
            raise SystemExit("Expected eight run directories in transcript")
        previous = iter(paths)
    failures = []
    reference = None
    for name in ("Enhanced", "Original", "Custom", "Hardcore"):
        off, on = (inspect_run(next(previous) if args.check_log else run(name, enabled), name, enabled)
                   for enabled in (False, True))
        changes = list(differences(off, on))
        # The three-point award is below the first level, so no rule should
        # change this particular fixture across presets either.
        if reference is None:
            reference = off
        else:
            changes.extend("preset" + path for path in differences(reference, off))
        print(name, changes or "PASS identical", flush=True)
        if changes:
            failures.append(name)
    if failures:
        raise SystemExit("Save differences: " + ", ".join(failures))
