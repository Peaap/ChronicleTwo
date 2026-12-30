"""Cold-load two disposable saves (R1) and optionally verify session shutdown (R2)."""
import argparse
import json
import msvcrt
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time


def require(ok, reason):
    if not ok:
        raise RuntimeError(reason)


def record(log, prefix):
    lines = [line for line in log.splitlines() if line.startswith(prefix)]
    require(len(lines) == 1, f"Expected one {prefix} record, got {lines}")
    return {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", lines[0])}


def launch(root, data, name, jump, slots=None, selected=None, shutdown=None):
    profile = root / name
    saves = profile / "saves"
    catalog = saves / "saves"
    catalog.mkdir(parents=True)
    if jump and shutdown != "quit":
        (saves / "cold.fixture").touch()
    if shutdown == "close":
        (saves / "close.fixture").touch()
    (profile / "config.json").write_text(json.dumps({
        "game": {"autosave": False, "skip_intro": True},
        "video": {"interpolation": False, "vsync": False},
    }))
    schedule = profile / "idle.input"
    schedule.write_text("0\n")
    if shutdown == "quit":
        # Enter the title menu, move to its last row, open Quit and confirm Yes.
        schedule.write_text("300 start\n306\n700 start\n706\n" +
                            "".join(f"{i} down\n{i+6}\n" for i in range(740, 980, 30)) +
                            "1000 start\n1006\n1040 right\n1046\n1080 cross\n1086\n")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        directory = profile / key
        directory.mkdir()
        env[key] = str(directory)
    env.update(DC2_NATIVE_60="1", SDL_AUDIO_DRIVER="dummy",
               DC2_TIMING_REPLAY="cold-load" if selected else "cold-create")
    if shutdown == "quit":
        env.pop("DC2_TIMING_REPLAY")
        env["DC2_LAUNCH_LANGUAGE"] = "1"
    elif shutdown == "selector":
        env["DC2_TIMING_REPLAY"] = "close-selector"
    if selected:
        for filename, content in slots.items():
            (catalog / filename).write_bytes(content)
        env["DC2_LAUNCH_SAVE"] = selected
    command = [root.parent / "darkchronicle-raster-build.exe", "--offscreen", "--window", "640x360",
               "--fast-load", "--run-dir", profile, "--save", saves, "--data", data,
               "--input", schedule, "--seed", "1234", "--frames", "1200" if shutdown == "quit" else "600",
               "--skip-events", "--invincible"]
    if jump:
        command.extend(["--jump", jump])
    path = profile / "run.log"
    print(path, flush=True)
    with path.open("wb") as output:
        start = time.perf_counter()
        subprocess.run(command, cwd=root.parent, env=env, stdout=output, stderr=subprocess.STDOUT,
                       check=True, timeout=180)
        duration = round(1000 * (time.perf_counter() - start))
    log = path.read_text(errors="replace")
    if shutdown:
        trigger = {"quit": "title quit confirmed", "close": "close during gameplay",
                   "selector": "close at language selector"}[shutdown]
        events = [line for line in log.splitlines() if line.startswith(("session: ", "host: stopped "))]
        require(events == [f"session: {trigger}", "session: quit returned",
                           "host: stopped input", "host: stopped audio", "host: stopped renderer",
                           "host: stopped window"], f"{name} unexpected shutdown sequence {events}")
        if shutdown in ("quit", "selector"):
            require("launcher: loaded " not in log, f"Unexpected campaign on {shutdown}")
            print(f"PASS {trigger}", flush=True)
            return
    for line in log.splitlines():
        if line.startswith("cold-fixture error="):
            raise RuntimeError(f"{name} {line}")
    play = record(log, "cold-play ")
    memory = record(log, "memory-loop ")
    require(memory["active"] > 0 and memory["leases"] > 0 and memory["over_budget"] == 0,
            f"Unexpected resource counts {memory}")
    require(0 < play["median_us"] <= play["p95_us"] and play["loop_ms"] > 0, "Invalid timings")
    files = {p.name: p.read_bytes() for p in catalog.iterdir() if p.is_file()}
    if selected:
        require(files == slots, "Save catalog changed during cold load")
        require(log.count("launcher: loaded ") == 1 and f"launcher: loaded {selected} " in log,
                "Wrong or repeated title selection")
    result = dict(play=play, resources=memory, process_ms=duration)
    print(name, result, flush=True)
    (profile / "result.json").write_text(json.dumps(result, indent=2))
    return play, files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sessions", action="store_true", help="R2 selector close, title quit and gameplay close")
    parser.add_argument("--build", type=Path, default=Path(__file__).resolve().parents[3] / "windows-native-build")
    parser.add_argument("--data", type=Path, default=Path(os.environ["LOCALAPPDATA"]) / "chronicletwo/data")
    args = parser.parse_args()
    build = args.build.resolve()
    data = args.data.resolve()
    with (build / ".kazarov-build.lock").open("a+b") as lock:
        lock.seek(0)
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        root = Path(tempfile.mkdtemp(prefix="cold-", dir=build))
        if args.sessions:
            launch(root, data, "selector", None, shutdown="selector")
            launch(root, data, "quit", "title", shutdown="quit")
        slots, expected = {}, {}
        for label, jump, destination in [("A", "dungeon:1:4", (2, 1, 4, 1234)), ("B", "town:0", (1, 0, -1, 5678))]:
            play, files = launch(root, data, "create-" + label, jump)
            require(tuple(play[k] for k in ("loop", "map", "floor", "money")) == destination,
                    f"Wrong fixture destination or money for {label}")
            require(len(files) == 1, f"Unexpected fixture files {list(files)}")
            filename = f"BESCES-51190dkcl{len(slots)}.json"
            slots[filename] = next(iter(files.values()))
            expected[filename] = play
        for label, filename in zip("AB", slots):
            play, _ = launch(root, data, label, "title", slots, filename, "close" if args.sessions else None)
            for key in ("loop", "map", "floor", "character", "melee", "ranged", "repairs", "money"):
                require(play[key] == expected[filename][key], f"{label} {key} differs from fixture")
        print("PASS cold A and B")
        if args.sessions:
            print("PASS single shutdown on gameplay close in A and B")


if __name__ == "__main__":
    main()
