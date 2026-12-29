"""Exercise each lab roster with the normal monster release path in disposable profiles."""
import concurrent.futures
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
EXE = ROOT / "windows-native-build/darkchronicle-raster-build.exe"
DATA = Path(os.environ["LOCALAPPDATA"]) / "chronicletwo/data.zip"


def valid_kit(stage, log):
    arsenal = re.search(r"lab arsenal weapons=(\d+) free=(\d+)", log)
    if not arsenal or int(arsenal[1]) < 111 or int(arsenal[2]) < 5:
        return False
    hp, defence, max_ids, monica_ids = (
        (48, 8, "2,24", "42,92"), (64, 16, "3,25", "54,94"),
        (96, 28, "4,29", "76,95"), (128, 34, "6,36", "58,103"),
        (160, 50, "7,37", "51,100"), (200, 70, "19,38", "80,107"),
        (240, 94, "20,34", "81,109"),
    )[stage]
    for actor, weapons in enumerate((max_ids, monica_ids)):
        if not re.search(rf"lab kit stage={stage} actor={actor} hp={hp} def={defence} "
                         rf"weapons={weapons} whp=[1-9]\d*,[1-9]\d*", log):
            return False
    robot = re.search(rf"lab ridepod stage={stage} core={246+stage} capacity=(\d+)/(\d+) "
                      r"energy=([1-9]\d*) parts=(\d+),(\d+),(\d+),(\d+)", log)
    return bool(robot and 0 < int(robot[1]) <= int(robot[2]) and all(int(v) for v in robot.groups()[3:]))


def sweep(stage):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("DC2_")}
    env.update(DC2_NATIVE_60="1", DC2_DUNGEON_LAB="1", DC2_LAB_SWEEP="1")
    with tempfile.TemporaryDirectory(prefix="ct-lab-") as directory:
        profile = Path(directory)
        (profile / "config.json").write_text(json.dumps({
            "game": {"autosave": False}, "video": {"interpolation": False}
        }), encoding="utf-8")
        cmd = [EXE, "--offscreen", "--window", "640x360", "--jump", f"dungeon:{stage}:1",
               "--fast-load", "--skip-events", "--invincible", "--run-dir", profile,
               "--save", profile / "saves", "--data", DATA, "--seed", "1234", "--frames", "550"]
        result = subprocess.run(cmd, cwd=EXE.parent, env=env, capture_output=True, timeout=90)
        log = result.stderr.decode(errors="replace")
        waves = re.findall(r"spawned=(\d+) progress=(\d+)/(\d+)", log)
        ok = (result.returncode == 0 and valid_kit(stage, log) and "lab load failed" not in log and "lab chest=1" in log
              and re.search(r"lab gate=[1-9]", log)
              and re.search(rf"lab ready stage={stage} .*pool=1 stone=1 aura=1 key=[1-9]\d+ .*live=5", log)
              and waves and waves[-1][1] == waves[-1][2]
              and sum(int(w[0]) for w in waves) == int(waves[-1][2]))
        print(f"Lab {stage+1}: {'PASS' if ok else 'FAIL'} | {len(waves)} waves | "
              f"{waves[-1][1:] if waves else 'no spawns'}", flush=True)
        if not ok:
            print("\n".join(line for line in log.splitlines() if "lab " in line)[-1200:], log[-300:])
        return bool(ok)


if __name__ == "__main__":
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        results = list(pool.map(sweep, range(7)))
    raise SystemExit(0 if all(results) else 1)
