"""Exercise registered enemies with disposable offscreen Dungeon Lab campaigns."""
import argparse
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile


def require(value, message):
    if not value:
        raise RuntimeError(message)


def lab(root, build, name, stage, frames, sweep=False, seed=1234):
    folder = root / name
    folder.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        (folder / key).mkdir()
        env[key] = str(folder / key)
    env.update(DC2_NATIVE_60="1", DC2_DUNGEON_LAB="1", DC2_TRACE_AI="1",
               DC2_LAB_SWEEP=str(int(sweep)), DC2_LAB_SIMULATE_ROSTER="1", SDL_AUDIO_DRIVER="dummy")
    (folder / "config.json").write_text(json.dumps({
        "game": {"autosave": False}, "video": {"interpolation": False, "vsync": False}}))
    cmd = [build / "darkchronicle-raster-build.exe", "--offscreen", "--window", "640x360",
           "--fast-load", "--skip-events", "--invincible", "--jump", f"dungeon:{stage}:1",
           "--run-dir", folder, "--save", folder / "saves", "--data", root / "data.zip",
           "--seed", str(seed), "--frames", str(frames)]
    (folder / "run.json").write_text(json.dumps(list(map(str, cmd))))
    with (folder / "run.log").open("w") as stream:
        subprocess.run(cmd, env=env, cwd=folder, check=True, timeout=120,
                       stdout=stream, stderr=subprocess.STDOUT)
    log = (folder / "run.log").read_text(errors="replace")
    require(f"lab ready stage={stage}" in log and "lab load failed" not in log, name)
    species = {int(line.split()[4]) for line in log.splitlines() if line.startswith("ai ")}
    print(name, len(species), "species", flush=True)
    return log


def trace(log):
    return [line for line in log.splitlines() if line.startswith(("variant ", "behavior ", "ai ", "lab wave "))]


def check_variant(log, health=380, speed=3):
    require("variant id=shore.flanker base=1 slot=0 hp=325 attack=44" in log, "wrong flanker")
    require(f"variant id=shore.captain base=188 slot=2 hp={health} attack=49 defense=33" in log,
            "wrong inherited captain")
    for name, base, phases in [
            ("flanker", 1, [(24, speed), (12, 0), (24, 3), (60, None)]),
            ("captain", 188, [(42, 4), (90, None), (18, 2)])]:
        rows = re.findall(rf"^behavior id=shore\.{name} base={base} step=(\d+) dx=(\S+) dz=(\S+)", log, re.M)
        cycle = [i for i, (ticks, _) in enumerate(phases) for _ in range(ticks)]
        require(len(rows) >= 2 * len(cycle), f"{name} did not cycle twice")
        for tick, (index, dx, dz) in enumerate(rows):
            phase = cycle[tick % len(cycle)]
            require(int(index) == phase, f"{name} phase at {tick}")
            expected = phases[phase][1]
            if expected is not None:
                require(abs(math.hypot(float(dx), float(dz)) - expected) < 0.001, f"{name} steering at {tick}")
        samples = [line.split() for line in log.splitlines() if line.startswith("ai ") and int(line.split()[4]) == base]
        require(len(samples) >= len(cycle), "missing actor trace")
        positions = [(float(s[-3]), float(s[-1])) for s in samples]
        require(max(math.dist(positions[0], pos) for pos in positions) > 10, f"{name} never moved")
        require(all(int(s[9]) == (325 if base == 1 else health) for s in samples), "unexpected life")



def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("build", "data", "sdk"):
        parser.add_argument("--" + key, type=Path, required=True)
    args = parser.parse_args()
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="enemies-", dir=build))
    print(root, flush=True)
    os.link(args.data.resolve(), root / "data.zip")
    try:
        run_cases(args, build, root)
    finally:
        (root / "data.zip").unlink()


def run_cases(args, build, root):
    shutil.copyfile(args.data.with_suffix(".json"), root / "data.json")
    mods = root / "GeoraMod"
    mods.mkdir()
    config = mods / "mods.json"
    source = args.sdk / "examples/shore-patrol"
    shutil.copytree(source, mods / "shore-patrol")
    def select(enabled):
        config.write_text(json.dumps(dict(schema_version=1, load_order=["shore-patrol"] if enabled else [])))

    select(False)
    baseline = trace(lab(root, build, "base", 3, 430))
    require(any(line.startswith("ai ") for line in baseline) and
            not any(line.startswith(("behavior ", "variant ")) for line in baseline), "invalid baseline")
    select(True)
    enabled = lab(root, build, "on", 3, 430)
    check_variant(enabled)
    replay = lab(root, build, "repeat", 3, 430)
    require(trace(enabled) == trace(replay), "seeded replay diverged")
    for stage in range(7):
        log = lab(root, build, f"sweep-{stage}", stage, 550, True)
        waves = re.findall(r"spawned=(\d+) progress=(\d+)/(\d+)", log)
        require(waves and waves[-1][1] == waves[-1][2] and
                sum(int(row[0]) for row in waves) == int(waves[-1][2]), f"stage {stage} roster")
        require(("variant id=" in log) == (stage == 3), "wrong placement")
        require("lab chest=1" in log and re.search(r"lab gate=[1-9]", log)
                and re.search(r"pool=1 stone=1 aura=1 key=[1-9]\d+ .*live=5", log), "lab fixtures")

    filename = "chronicle.gameplay.json"
    doc = json.loads((source / filename).read_bytes())
    (mods / "shore-patrol").rename(root / "original")
    def mount_zip():
        with zipfile.ZipFile(mods / "shore-patrol.zip", "w", compression=zipfile.ZIP_STORED) as archive:
            archive.writestr(filename, json.dumps(doc))

    doc["enemies"][2]["stats"]["hp"] = 444
    first = doc["enemies"][0]["behavior"]["steps"][0]
    first["speed"] = 5
    mount_zip()
    check_variant(lab(root, build, "edited", 3, 430), 444, 5)
    select(False)
    require(trace(lab(root, build, "disabled", 3, 430)) == baseline, "disabled differs from baseline")
    select(True)
    check_variant(lab(root, build, "reenabled", 3, 430), 444, 5)
    first["ticks"] = 0
    mount_zip()
    rejected = lab(root, build, "bad", 3, 430)
    require("invalid gameplay value for ticks" in rejected and trace(rejected) == baseline,
            "invalid behavior was not rejected atomically")
    print("PASS seeded replay, all seven rosters, edited ZIP, disable and invalid pack fallback")


if __name__ == "__main__":
    main()
