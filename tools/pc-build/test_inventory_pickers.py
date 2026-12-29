"""Offscreen menu replays at native 60 Hz with isolated saves and scripted input."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def click(tick, dx, dy):
    # A relative delta persists until the next input line.
    return f"{tick} mouse:{dx},{dy}\n{tick+1}\n{tick+70} mouse1\n{tick+76}\n"


def run(exe, data, out, menu, device):
    path = out / f"{menu}-{device}"
    saves = path / "saves"
    saves.mkdir(parents=True)
    (saves / "picker.fixture").touch()
    (path / "balance.json").write_text('{"preset":"Enhanced"}')
    (path / "config.json").write_text(json.dumps({
        "video": {"interpolation": False},
        "game": {"autosave": False, "auto_use_event_item": False},
    }))
    env = {k: v for k, v in os.environ.items() if not k.startswith("DC2_")}
    env.update(DC2_NATIVE_60="1", DC2_TIMING_REPLAY="picker-" + menu)
    gate = menu in ("key", "wrong")
    if gate:
        env.update(DC2_TIMING_REPLAY="back-floor", DC2_BACK_TEST="picker")
    controls = "300 square\n306\n" if gate else "300 triangle\n306\n"
    if device == "mouse":
        controls += click(480, *{"key": (2, 49), "wrong": (2, 24),
                                 "tank": (2, -100), "race": (100, -129)}[menu])
        if menu == "race":
            controls += click(680, -170, 160)
    else:
        if menu != "wrong":
            controls += "490 down\n496\n"
        controls += "550 cross\n556\n"
        if menu == "race":
            controls += "690 left\n696\n750 cross\n756\n"
    script = path / "controls.input"
    script.write_text(controls)
    cmd = [exe, "--offscreen", "--window", "960x540", "--jump",
           "dungeon:0:3" if gate else "town:10", "--fast-load", "--run-dir", path,
           "--save", saves, "--data", data, "--input", script, "--seed", "1234",
           "--frames", "856", "--screenshot", path / "result.png"]
    if gate:
        cmd.extend(["--skip-events", "--invincible"])
    log = path / "game.log"
    with log.open("wb") as stream:
        result = subprocess.run(cmd, cwd=exe.parent, env=env, stdout=stream,
                                stderr=subprocess.STDOUT, timeout=120)
    text = log.read_text(errors="replace")
    selected = re.findall(r"gate selection (\d+)", text)
    entered = "gate action enter" in text and "wood state=2 enemies=3" in text
    ok = {
        "key": selected == ["429"] and entered,
        "wrong": len(selected) == 1 and int(selected[0]) not in (0, 429)
                 and "gate action enter" not in text and "wood state=2" not in text,
        "tank": text.count("picker aquarium slot=3") == 1,
        "race": text.count("picker registered item=325") == 1,
    }[menu]
    ok = ok and result.returncode == 0 and "wood FAIL" not in text and (path / "result.png").exists()
    print(path.name, "PASS" if ok else "FAIL", flush=True)
    return ok


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix="picker-", dir=args.output)).resolve()
    print(root, flush=True)
    results = [run(args.exe.resolve(), args.data.resolve(), root, menu, device)
               for menu in ("race", "tank", "key", "wrong") for device in ("mouse", "pad")]
    raise SystemExit(0 if all(results) else 1)
