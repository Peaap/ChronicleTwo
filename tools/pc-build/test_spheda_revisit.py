"""Replay the Underground Channel entry prompt with disposable saves at 60 Hz."""
import csv
import json
import os
from pathlib import Path
import subprocess
import tempfile

BUILD = Path(__file__).resolve().parents[3] / "windows-native-build"
DATA = Path(os.environ["LOCALAPPDATA"]) / "chronicletwo/data.zip"


def check(case, selection, frames, expected):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("DC2_")}
    env.update(DC2_NATIVE_60="1", DC2_GAMEPLAY_STATS="1", DC2_TIMING_REPLAY=case)
    with tempfile.TemporaryDirectory(prefix="ct-revisit-") as folder:
        root = Path(folder)
        (root / "config.json").write_text(json.dumps({
            "game": {"autosave": False}, "video": {"interpolation": False, "vsync": False}
        }))
        (root / "balance.json").write_text('{"guaranteed_spheda":true}')
        schedule = root / "schedule.input"
        schedule.write_text(selection)
        result = subprocess.run([
            BUILD / "darkchronicle-raster-build.exe", "--offscreen", "--window", "800x450",
            "--jump", "dungeon:0:3", "--fast-load", "--run-dir", root, "--save", root / "saves",
            "--data", DATA, "--input", schedule, "--seed", "1234", "--frames", str(frames),
            "--skip-events", "--invincible"
        ], cwd=BUILD, env=env, capture_output=True, timeout=90)
        if result.returncode:
            raise RuntimeError(result.stderr[-1500:])
        stats, = (root / "saves/gameplay-stats").glob("*.csv")
        with stats.open(newline="") as stream:
            events = [row["event"] for row in csv.DictReader(stream)]
        tracked = {"floor_enter", "floor_clear", "spheda_revisit", "spheda_course_ready",
                   "spheda_win", "spheda_medal", "spheda_loss"}
        observed = [e for e in events if e in tracked]
        if observed != expected:
            raise AssertionError((case, events, expected))
        print(case, observed, "PASS")


if __name__ == "__main__":
    # A completed hole must go straight to field control without waiting for a choice.
    check("revisit-spheda-complete", "0\n", 500, ["floor_enter"])
    check("revisit-spheda", "340 cross\n346\n", 500, ["floor_enter"])
    choose = "300 down\n305\n340 cross\n346\n"
    swing = "500 cross\n504\n570 cross\n574\n590 cross\n594\n732 cross\n736\n"
    dismiss = "".join(f"{n} cross\n{n+4}\n" for n in range(1100, 2000, 100))
    check("revisit-spheda", choose + swing + dismiss, 2050,
          ["spheda_revisit", "spheda_course_ready", "floor_enter", "spheda_win", "spheda_medal"])
