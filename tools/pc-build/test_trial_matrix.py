"""Exercise each campaign battle entry and return to a disposable parent floor."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import os
import subprocess
import tempfile
import re

events = [21010,21020,22030,23020,23030,24010,24020,25010,25020,25030,
          26010,26020,26030,26040,26050,27010,27020,27030,27040,27050,
          27060,27070,28010,28020]
parser = argparse.ArgumentParser()
parser.add_argument("--build", type=Path, default=Path(__file__).resolve().parents[3]/"windows-native-build")
parser.add_argument("--data", required=True)
parser.add_argument("--violations", action="store_true", help="Forfeit one Hard Rush per rule")
parser.add_argument("ids", nargs="*", type=int)
args = parser.parse_args()
build = args.build.resolve()
root = Path(tempfile.mkdtemp(prefix="battle-", dir=build/"launcher-check"))
print(root, flush=True)


def run(event):
    d = root/str(event)
    (d/"saves").mkdir(parents=True)
    (d/"config.json").write_text('{"game":{"dialogue_auto_advance":true,"autosave":true,"skip_intro":true},"video":{"interpolation":false,"vsync":false}}')
    (d/"balance.json").write_text('{"preset":"Enhanced"}')
    controls = "380 r2\n390\n"
    if args.violations:
        controls = "380 l1\n390\n" + "".join(f"{396+8*i} up\n{400+8*i}\n" for i in range(event))
    (d/"schedule.input").write_text("30 cross\n40\n300 r2\n310\n" + controls + "450 l2\n550\n")
    env = {k:v for k,v in os.environ.items() if not k.startswith("DC2_")}
    env.update(DC2_NATIVE_60="1", DC2_TIMING_REPLAY="back-floor", DC2_BACK_TEST="trial",
               DC2_TRIAL_BOSS=str(event), DC2_GAMEPLAY_STATS="1")
    if args.violations:
        del env["DC2_TRIAL_BOSS"]
        env["DC2_TRIAL_OUTCOME"] = "violation"
    with (d/"run.log").open("wb") as log:
        try:
            rc = subprocess.run([build/"darkchronicle-raster-build.exe","--offscreen","--window","320x180",
                "--jump","dungeon:1:4","--fast-load","--run-dir",d,"--save",d/"saves","--data",args.data,
                "--input",d/"schedule.input","--seed","1234","--frames","1230","--screenshot",d/"end.png",
                "--skip-events"], cwd=build, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=100).returncode
        except subprocess.TimeoutExpired:
            rc = "timeout"
    text = (d/"run.log").read_text(errors="replace")
    # Symbol initialization can warn independently at process start. Keep it visible
    # without classifying it as a failed combat assertion.
    if "SymInitialize FAILED" in text:
        print(event, "warning: debug symbols unavailable", flush=True)
    clean = rc == 0 and not re.search(r"(trial|floor-snapshot|wood) FAIL|crash:|no handler event_", text)
    restored = "matched=1 campaign=1 rng=1" in text
    ok = (clean and restored and f"arena event={event} " in text
          and "trial PASS return=1" in text and "money=750" in text)
    if event == 27010:
        ok = ok and all(f"RUN SYS_SCRIPT {phase}" in text for phase in (29000, 29001))
    if args.violations:
        ok = clean and restored and "trial PASS rollback" in text and "trial isolated" in text
    print(event, "PASS" if ok else "FAIL", rc, sorted(set(re.findall(r"arena event=\d+ monster=(\d+)",text))), flush=True)
    return ok


with ThreadPoolExecutor(max_workers=3) as pool:
    results = list(pool.map(run,range(1,5) if args.violations else args.ids or events))
raise SystemExit(int(not all(results)))
