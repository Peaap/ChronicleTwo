"""Cold-load disposable saves (R1), verify shutdown (R2) or replay native Home (R3)."""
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


def mouse_input():
    # At 640x360 a logical unit spans 0.9375 horizontal and 0.75 vertical
    # counts. Each new menu captures the pointer at (256, 240).
    events = {40: "mouse1", 90: "mouse:185,-92", 100: "mouse1", 120: "mouse2"}
    for start, slot in [(160, 0), (620, 1), (1080, 0)]:
        if start != 160:
            events[start] = "mouse:185,-92"
        events[start+20] = "mouse1"
        events[start+50] = "mouse:-185,96" if slot else "mouse:-185,56"
        events[start+60] = "mouse1"
        if start < 1080:
            events.update({start+180: "mouse4", start+270: "mouse:-120,107",
                           start+280: "mouse1", start+300: "mouse2", start+320: "mouse1",
                           start+350: "mouse:190,-76", start+360: "mouse1"})
    return "".join(f"{tick} {key}\n{tick+1}\n" for tick, key in sorted(events.items()))


def home_input(scripted_exit=False):
    presses = {40: "start", 80: "down", 100: "cross", 120: "circle"}
    for start, slot in [(160, 0), (620, 1), (1080, 0)]:
        if start != 160:  # Cancel restores focus to Continue.
            presses[start] = "down"
        presses.update({start+20: "cross", start+60: "cross"})
        if slot:
            presses[start+40] = "down"
        if scripted_exit:
            if slot:
                break
            continue
        if start < 1080:
            presses.update({start+180: "triangle", start+250: "up", start+270: "up",
                            start+285: "cross", start+300: "circle",
                            start+320: "cross", start+340: "right", start+360: "cross"})
    return "".join(f"{tick} {key}\n{tick+4}\n" for tick, key in sorted(presses.items()))


def launch(root, data, name, jump, slots=None, selected=None, shutdown=None, home=None):
    profile = root / name
    saves = profile / "saves"
    catalog = saves / "saves"
    catalog.mkdir(parents=True)
    if jump and shutdown != "quit":
        (saves / "cold.fixture").touch()
    if shutdown == "close":
        (saves / "close.fixture").touch()
    if shutdown == "close-return":
        (saves / "close-return.fixture").touch()
    (profile / "config.json").write_text(json.dumps({
        "input": {"bindings": {"triangle": ["Mouse4"]}} if name == "mouse" else {},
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
    if home:
        (saves / "home.fixture").touch()
        if name == "exit-flag":
            (saves / "exit-flag.fixture").touch()
        schedule.write_text(mouse_input() if name == "mouse" else home_input(name == "exit-flag"))
        env.update(DC2_NATIVE_HOME="1", DC2_TIMING_REPLAY="cold-load")
    if selected or home:
        for filename, content in slots.items():
            (catalog / filename).write_bytes(content)
        if selected:
            env["DC2_LAUNCH_SAVE"] = selected
    command = [root.parent / "darkchronicle-raster-build.exe", "--offscreen", "--window", "640x360",
               "--fast-load", "--run-dir", profile, "--save", saves, "--data", data,
               "--input", schedule, "--seed", "1234", "--frames", "1340" if home else "1200" if shutdown == "quit" else "600",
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
                   "close-return": "close during return",
                   "selector": "close at language selector"}[shutdown]
        events = [line for line in log.splitlines() if line.startswith(("session: ", "host: stopped "))]
        require(events == [f"session: {trigger}", "session: quit returned",
                           "host: stopped input", "host: stopped audio", "host: stopped renderer",
                           "host: stopped window"], f"{name} unexpected shutdown sequence {events}")
        if shutdown == "close-return":
            require(log.count("home: confirmed") == 1 and log.index("home: confirmed") < log.index(trigger)
                    and "home: retired" not in log, "Close lost during Home transition")
            require(record(log, "cold-play ")["loop"] == 2, "Expected close from dungeon")
            require({p.name: p.read_bytes() for p in catalog.iterdir() if p.is_file()} == slots, "Save catalog changed")
            print(f"PASS {trigger}", flush=True)
            return
        if shutdown in ("quit", "selector"):
            require("launcher: loaded " not in log, f"Unexpected campaign on {shutdown}")
            print(f"PASS {trigger}", flush=True)
            return
    for line in log.splitlines():
        if line.startswith("cold-fixture error="):
            raise RuntimeError(f"{name} {line}")
    if home:
        visits = [record(line, "cold-play ") for line in log.splitlines() if line.startswith("cold-play ")]
        scripted = name == "exit-flag"
        order = list(slots) if scripted else list(slots) + [next(iter(slots))]
        require(re.findall(r"launcher: loaded (\S+)", log) == order, "Wrong Home selection order")
        require(len(visits) == len(order), f"Missing field control: {visits}")
        for visit, filename in zip(visits, order):
            for key in ("loop", "map", "floor", "character", "melee", "ranged", "repairs", "money"):
                require(visit[key] == home[filename][key], f"{filename} {key} differs from cold launch")
        if scripted:
            require(log.count("home: retired") == 1 and "home: confirmed" not in log
                    and log.index("home: set dungeon exit_flag") < log.index("home: retired loop=2")
                    < log.index(f"launcher: loaded {order[1]} "), "Dungeon exit skipped retirement")
            require({p.name: p.read_bytes() for p in catalog.iterdir() if p.is_file()} == slots, "Save catalog changed")
            print("PASS scripted exit and cold B match", flush=True)
            return
        require(log.count("home: confirmed") == log.count("home: retired") == 2, "Wrong return count")
        require(log.count("home: page=load") == 4 and log.count("home: load cancelled") == 1
                and log.index("home: load cancelled") < log.index("launcher: loaded "), "Missing cancel and retry")
        require(log.count("home: return cancelled") == 2, "Cancel did not preserve gameplay")
        require(re.findall(r"home: retired loop=(\d+)", log) == ["2", "1"], "Wrong retired modes")
        resources = [record(line, "memory-loop ") for line in log.splitlines() if line.startswith("memory-loop ")]
        require(len(resources) == 3 and all(r["over_budget"] == 0 for r in resources), "Arena budget exceeded")
        if name == "mouse":
            require(all(f"home: mouse=1 loop={loop} " in log for loop in (1, 2)), "Missing gameplay clicks")
        require({p.name: p.read_bytes() for p in catalog.iterdir() if p.is_file()} == slots, "Save catalog changed")
        print("PASS", name, visits, flush=True)
        return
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
    parser.add_argument("--home", action="store_true")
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
            expected[filename] = play
        print("PASS cold A and B")
        if args.home:
            for device in ("controller", "mouse"):
                launch(root, data, device, "title", slots, home=expected)
            launch(root, data, "close-return", "title", slots, shutdown="close-return", home=expected)
            launch(root, data, "exit-flag", "title", slots, home=expected)
        if args.sessions:
            print("PASS single shutdown on gameplay close in A and B")


if __name__ == "__main__":
    main()
