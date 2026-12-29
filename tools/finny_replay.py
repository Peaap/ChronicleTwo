"""Replay event 502 at native 60 Hz and verify the resulting saves in disposable profiles."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

def run(exe, data, output, case, scenario, keys, frames, item, count):
    with tempfile.TemporaryDirectory(prefix="ct-finny-") as root:
        profile = Path(root)
        saves = profile / "saves"
        saves.mkdir()
        (saves / "finny.fixture").touch()
        (profile / "config.json").write_text(json.dumps({
            "video": {"interpolation": False}, "game": {"autosave": False}
        }), encoding="utf8")
        script = profile / "schedule.input"
        script.write_text("0\n" + "".join(f"{t} {key}\n{t+5}\n" for t, key in keys), encoding="ascii")
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith("DC2_")}
        env.update(DC2_NATIVE_60="1", DC2_TIMING_REPLAY=scenario)
        log = output / f"{case}.log"
        with log.open("wb") as out:
            subprocess.run([exe, "--offscreen", "--window", "800x450", "--jump", "town:95", "--fast-load",
                            "--run-dir", profile, "--save", saves, "--data", data, "--input", script,
                            "--input-fields", "--seed", "1234", "--frames", str(frames),
                            "--screenshot", output / f"{case}.png"], cwd=exe.parent, env=env,
                           stdout=out, stderr=subprocess.STDOUT, check=True, timeout=180)
        text = log.read_text(errors="replace")
        assert "script guard: ext 558" not in text and "illegal function call ext 558:" not in text, log
        assert "illegal function call ext 40:" not in text, log
        files = list((saves / "saves").glob("*.json"))
        if not item:
            assert not files and "timing ready" in text, log
            return
        assert len(files) == 1, log
        saved = json.loads(files[0].read_text(encoding="utf8"))["save"]
        race = 3 if scenario == "finny-master" else 0
        wins = 1 if scenario == "finny-first" else 2
        assert saved["short_flag"][22 + race] == wins
        next_prize = (391, 1) if race == 3 else (225, 3) if wins == 1 else (272, 1)
        assert "finny next=%d quantity=%d" % next_prize in text, log
        bag = saved["user_data"]["used_data"]
        prizes = [(i, slot) for i, slot in enumerate(bag) if slot.get("item_no") in (61, 175, 176, 183, 184, 225, 391)]
        assert len(prizes) == 1 and prizes[0][0] < 138 and prizes[0][1]["item_no"] == item, log
        if item in (175, 176, 183, 184):
            assert prizes[0][1]["attach"]["num"] == count
        for n in (1, 2):
            marker = f"finny load={n} item={item} count={count} restored={count} wins={wins} overflow=0"
            assert text.count(marker) == 1, log
        if scenario == "finny-full":
            assert "finny overflow=1" in text and "bread=2/2" in text, log
        print(case, "passed", item, count, flush=True)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("exe", "data", "output"):
        parser.add_argument("--" + name, required=True, type=Path)
    parser.add_argument("--case", action="append", choices=("choice", "overflow", "full", "first", "exchange", "keep", "cancel"))
    args = parser.parse_args()
    args.output.mkdir(exist_ok=True, parents=True)
    nav = [(1360, "down")]
    accept = [(1420, "cross"), (1550, "cross"), (1640, "cross")]
    move = [(1850, "square"), (1900, "up"), (1950, "square"), (2000, "up"),
            (2050, "square"), (2150, "circle"), (2300, "circle")]
    for case in [
        ("choice", "finny-prize", nav, 1410, None, 0),
        ("overflow", "finny-full", nav + accept, 1840, None, 0),
        ("full", "finny-full", nav + accept + move, 2550, 183, 3),
        ("first", "finny-first", accept, 2550, 61, 1),
        ("exchange", "finny-master", nav + accept, 2550, 183, 6),
        ("keep", "finny-master", accept, 2550, 391, 1),
        ("cancel", "finny-prize", [(1420, "circle")] + accept[1:], 2550, 225, 3),
    ]:
        if not args.case or case[0] in args.case:
            run(args.exe.resolve(), args.data.resolve(), args.output.resolve(), *case)
