"""Collect isolated native 60 Hz weapon trials using the Windows-native staging build."""
import argparse
import csv
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from balance import ROOT, effective_attack, load

def trial(build, root, items, item, preset, mode):
    schedule = {
        "swing": "8 cross\n18\n",
        "repeat": "8 l1\n14 l1 cross\n185 l1\n198\n",
        "tap": "8 l1\n14 l1 cross\n18 l1\n55\n",
        "chain": "8 l1\n" + "".join(f"{t} l1 cross\n{t+4} l1\n" for t in (14, 46, 78, 110, 142)) + "193\n",
        "hold": "8 l1\n145 l1 cross\n149 l1\n195\n",
    }[mode]
    run = root / f"{preset}-{item}-{mode}"
    saves = run / "saves"
    saves.mkdir(parents=True)
    (run / "schedule.input").write_text(schedule)
    (run / "config.json").write_text(json.dumps({"game":{"autosave":False},"video":{"interpolation":False,"vsync":False}}))
    (run / "balance.json").write_text(json.dumps({"preset":preset}))
    env = {k:v for k,v in os.environ.items() if not k.startswith("DC2_")}
    env.update(DC2_NATIVE_60="1", DC2_TIMING_REPLAY="combat", DC2_GAMEPLAY_STATS="1", DC2_TEST_WEAPON=str(item))
    cmd = [build/"darkchronicle-raster-build.exe","--offscreen","--window","480x270","--jump","dungeon:3:1",
           "--fast-load","--run-dir",run,"--save",saves,"--data",Path(env["LOCALAPPDATA"])/"chronicletwo/data",
           "--input",run/"schedule.input","--seed","1234","--frames","120" if mode in ("tap","swing") else "240",
           "--input-fields","--skip-events","--invincible"]
    log = run / "game.log"
    with log.open("wb") as output:
        subprocess.run(cmd, cwd=build, env=env, stdout=output, stderr=subprocess.STDOUT, timeout=90, check=True)
    return inspect_trial(run, items, item, preset, mode)


def inspect_trial(run, items, item, preset, mode):
    ranged = items[item]["family"] in (2, 4)
    saves = run / "saves"
    text = (run / "game.log").read_text(errors="replace")
    stats = re.search(rf"weapon-test id={item} raw=(\d+) attack=(\d+)", text)
    shots = re.findall(rf"shot-test field=(\d+) id={item} wear=([\d.]+)",text)
    fields = [int(f) for f,_ in shots]
    spells = re.findall(r"spell-test field=(\d+) power=([\d.]+) damage=(-?\d+)",text)
    events = []
    for file in (saves/"gameplay-stats").glob("*.csv"):
        with file.open() as src:
            events.extend(row for row in csv.DictReader(src) if row["item"] == str(item))
    wear = [float(row["amount"]) for row in events if row["event"] == "wear"]
    hits = [float(row["amount"]) for row in events if row["event"] == "monster_hp_lost"]
    print(run.name, stats.groups() if stats else None, "fields", fields[:16], "spells", spells[:6],
          "wear", len(wear), wear[:2], "hits", hits[:4], flush=True)
    assert stats and wear and all(row["preset"] == preset for row in events)
    raw, attack = map(int, stats.groups())
    assert attack == (effective_attack(items[item], raw) if preset == "Enhanced" else raw)
    if ranged:
        assert fields and len(fields) == len(wear)
        assert all(abs(float(shot[1])-cost) < 0.001 for shot, cost in zip(shots, wear))
        if mode == "repeat" and items[item]["family"] == 2:
            # These are actual release-to-release intervals including the firing motion.
            periods = {30:39, 33:25, 34:27, 38:5.5, 39:43, 40:5} if preset == "Enhanced" else {
                30:35, 33:23, 34:23, 38:6, 39:35, 40:6}
            period = periods[item]
            assert len(fields) >= 4 and fields[-1] <= 186 and fields[-1] + period >= 185
            assert all(abs(t-fields[0]-i*period) <= 0.5 for i,t in enumerate(fields)), fields
        if items[item]["family"] == 4:
            assert [int(f) for f,_,_ in spells] == fields
            presses = [int(t) for t in re.findall(r"timing attack (\d+)", text)]
            assert len(fields) == len(presses) == (5 if mode == "chain" else 1)
            assert all(9 <= f-p <= 12 for p,f in zip(presses,fields)), (presses,fields)
            if preset == "Enhanced":
                assert all(float(power) == 1.3 for _,power,_ in spells)
                assert len({damage for _,_,damage in spells}) == 1
            elif mode == "tap":
                assert float(spells[0][1]) < 1.3
    else:
        assert hits
    return fields, spells

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("cases", nargs="*", help="item:mode:preset, defaults to the four-tree regression suite")
    parser.add_argument("--build", type=Path, default=ROOT.parents[1]/"windows-native-build")
    args = parser.parse_args()
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="branches-",dir=build/"launcher-check"))
    print(root, flush=True)
    items, _, _ = load(ROOT)
    failed = []
    cases = args.cases or ([f"{n}:repeat:Enhanced" for n in (30,33,34,38,39,40)]
                           + [f"{n}:repeat:Original" for n in (34,39,40)]
                           + [f"{n}:chain:Enhanced" for n in (101,102,108,109)]
                           + [f"108:{mode}:{preset}" for mode in ("tap","hold") for preset in ("Enhanced","Original")]
                           + [f"{n}:swing:Enhanced" for n in (20,21,60,81,83,88)])
    for case in cases:
        item, mode, preset = case.split(":")
        try:
            trial(build, root, items, int(item), preset, mode)
        except (AssertionError, subprocess.SubprocessError) as error:
            print("FAIL", case, str(error)[:120], flush=True)
            failed.append(case)
    if failed:
        raise SystemExit(str(failed))
