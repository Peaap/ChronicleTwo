"""Cold-load disposable saves, verify shutdown, replay Home or soak alternating campaigns."""
import argparse
import json
import msvcrt
import os
from pathlib import Path
import re
import shutil
import statistics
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


def home_input(scripted_exit=False, count=3):
    presses = {40: "start", 80: "down", 100: "cross", 120: "circle"}
    for index in range(count):
        start, slot = 160 + 460 * index, index % 2
        if start != 160:  # Cancel restores focus to Continue.
            presses[start] = "down"
        presses.update({start+20: "cross", start+60: "cross"})
        if slot:
            presses[start+40] = "down"
        if scripted_exit:
            if slot:
                break
            continue
        if index + 1 < count:
            presses.update({start+180: "triangle", start+250: "up", start+270: "up",
                            start+285: "cross", start+300: "circle",
                            start+320: "cross", start+340: "right", start+360: "cross"})
    return "".join(f"{tick} {key}\n{tick+4}\n" for tick, key in sorted(presses.items()))


def launch(root, data, name, jump, slots=None, selected=None, shutdown=None, home=None, count=3,
           plugin_fixture=None, field_frames=600):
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
    spatial = int(os.getenv("DC2_TEST_SPATIAL_AUDIO", "0"))
    require(spatial in (0, 1, 2), "Use 0, 1 or 2 for DC2_TEST_SPATIAL_AUDIO")
    (profile / "config.json").write_text(json.dumps({
        "audio": {"spatial_audio": spatial},
        "input": {"bindings": {"triangle": ["Mouse4"]}} if name == "mouse" else {},
        "game": {"autosave": False, "skip_intro": True},
        "video": {"interpolation": False, "vsync": False},
    }))
    schedule = profile / "idle.input"
    schedule.write_text("0\n")
    if name.startswith("acoustic-"):
        # Cold fixture creation uses the presentation clock. Keep moving
        # through the initial fade and strike once field control is active.
        schedule.write_text("0\n" + "".join(f"{t} 128 0 128 128\n{t+8} cross 128 0 128 128\n"
                                             for t in range(12, 540, 16)))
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
    if name == "soak" and os.getenv("DC2_TEST_HOME_MUSIC"):
        shutil.copytree(os.environ["DC2_TEST_HOME_MUSIC"], profile/"soundtrack"/"home")
    if home:
        (saves / "home.fixture").touch()
        if name == "exit-flag":
            (saves / "exit-flag.fixture").touch()
        schedule.write_text(mouse_input() if name == "mouse" else home_input(name == "exit-flag", count))
        env.update(DC2_NATIVE_HOME="1", DC2_TIMING_REPLAY="cold-load")
    if selected or home:
        for filename, content in slots.items():
            (catalog / filename).write_bytes(content)
        if selected:
            env["DC2_LAUNCH_SAVE"] = selected
    command = [root.parent / "darkchronicle-raster-build.exe", "--offscreen", "--window", "640x360",
               "--fast-load", "--run-dir", profile, "--save", saves, "--data", data,
               "--input", schedule, "--seed", "1234", "--frames", str(460*count-40) if home else "1200" if shutdown == "quit" else str(field_frames),
               "--skip-events", "--invincible"]
    if jump:
        command.extend(["--jump", jump])
    if plugin_fixture:
        plugin_fixture(profile)
    path = profile / "run.log"
    print(path, flush=True)
    # Buffered retail stdout can land mid-record in stderr during a long soak.
    with path.open("wb") as output, (profile / "retail.log").open("wb") as retail:
        start = time.perf_counter()
        subprocess.run(command, cwd=root.parent, env=env, stdout=retail, stderr=output,
                       check=True, timeout=max(180, count*35))
        duration = round(1000 * (time.perf_counter() - start))
    log = path.read_text(errors="replace")
    if spatial and not shutdown:
        modes = re.findall(r"campaign-spatial requested=(\d+) active=(\d+) frames=\d+ faults=(\d+)", log)
        require(modes and all(tuple(map(int, m)) == (spatial, spatial, 0) for m in modes),
                f"{name} spatial renderer unavailable or failed: {modes}")
        rooms = [record(line, "campaign-acoustics ") for line in log.splitlines()
                 if line.startswith("campaign-acoustics ")]
        require(len(rooms) == len(modes) and all(r["updates"] > 0 and r["blocked"] <= r["traces"]
                                               for r in rooms), f"{name} missing acoustic updates: {rooms}")
        if name.startswith("acoustic-"):
            probe = record(log, "campaign-spatial ")
            require(probe["frames"] > 0 and rooms[0]["traces"] > 0, f"{name} silent replay: {probe}, {rooms}")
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
        order = list(slots) if scripted else [list(slots)[i % 2] for i in range(count)]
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
        require(log.count("home: confirmed") == log.count("home: retired") == count-1, "Wrong return count")
        require(log.count("home: page=load") == count+1 and log.count("home: load cancelled") == 1
                and log.index("home: load cancelled") < log.index("launcher: loaded "), "Missing cancel and retry")
        require(log.count("home: return cancelled") == count-1, "Cancel did not preserve gameplay")
        require(re.findall(r"home: retired loop=(\d+)", log) == [str(v["loop"]) for v in visits[:-1]], "Wrong retired modes")
        resources = [record(line, "memory-loop ") for line in log.splitlines() if line.startswith("memory-loop ")]
        require(len(resources) == count and all(r["over_budget"] == 0 for r in resources), "Arena budget exceeded")
        if name == "mouse":
            require(all(f"home: mouse=1 loop={loop} " in log for loop in (1, 2)), "Missing gameplay clicks")
        require({p.name: p.read_bytes() for p in catalog.iterdir() if p.is_file()} == slots, "Save catalog changed")
        if name == "soak":
            summarize_soak(profile, log, visits, resources)
        print("PASS", name, len(visits), "visits", flush=True)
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


def verify_audio(log, visits):
    audio = [record(line, "campaign-audio ") for line in log.splitlines() if line.startswith("campaign-audio ")]
    require(len(audio) == len(visits) and not any(a["home"] or a["dialogue"] for a in audio),
            "Missing audio probes or stale Home or dialogue streams")
    # Music can be at a different note. Compare the same destination after warm-up
    # and allow variation in polyphony, but not accumulating streams or messages.
    for offset in (2, 3):
        rows = audio[offset::2]
        for key in ("ports", "voices", "queued"):
            values = [a[key] for a in rows]
            if key == "voices":
                require(not all(a < b for a, b in zip(values, values[1:])), "Steady growth in audio voices")
            else:
                require(len(set(values)) == 1, f"Audio {key} changed after warm-up")
            print(visits[offset]["loop"], "audio", key, min(values), max(values))
    print("PASS campaign audio", len(audio), "visits", flush=True)
    return audio


def summarize_soak(profile, log, visits, resources):
    def records(prefix):
        return [record(line, prefix) for line in log.splitlines() if line.startswith(prefix)]

    states, memory = records("campaign-state "), records("campaign-memory ")
    audio = verify_audio(log, visits)
    playing, retired = records("campaign-events "), records("campaign-retired ")
    returns = [int(t) for t in re.findall(r"home: confirmed frame=\d+ ms=(\d+)", log)]
    menus = [int(t) for t in re.findall(r"home: page=main frame=\d+ ms=(\d+)", log)][2:]
    n = len(visits)
    require(len(states) == len(memory) == len(playing) == n, "Missing campaign probes")
    require(len(returns) == len(menus) == len(retired) == n-1, "Missing retirement probes")
    for i, (v, state, events) in enumerate(zip(visits, states, playing)):
        dungeon = int(v["loop"] == 2)
        require(state["actors"] == events["actors"] > 0 and not events["errors"], "Actor lifecycle mismatch")
        require(events["enters"] == dungeon and not events["exits"], "Unexpected floor events")
        require(state["native"] and not state["interpolation"] and not state["title_audio"], "Gameplay mode mismatch")
        require(state["ticks"] == state["presents"] == 30 and not state["display"], "Unexpected extra presentation")
        require(state["listeners"] == states[0]["listeners"], "Listener count changed")
        if i < n-1:
            require(retired[i] == dict(actors=0, errors=0, enters=dungeon, exits=dungeon), "Unbalanced retirement")
    elapsed = [end-start for start, end in zip(returns, menus)]
    report = dict(warmup=2, measured=n-2, return_ms=elapsed, visits=visits, states=states, memory=memory,
                  arenas=resources, audio=audio, events=playing, retired=retired)
    (profile/"soak.json").write_text(json.dumps(report, indent=2))
    print("Return to Home ms", statistics.median(elapsed[1:]), max(elapsed[1:]))
    for offset in (2, 3):
        rows = resources[offset::2]
        for key in ("active", "owners", "textures", "images", "mapped", "mappings"):
            require(len({r[key] for r in rows}) == 1, f"Live {key} changed after warm-up")
        samples = memory[offset::2]
        require(all(r["private"] and r["busy"] and r["adapters"] for r in samples), "Missing memory counters")
        # Long runs can catch persistent growth even when occasional frees
        # break the monotonic check. Compare like destinations after startup
        # caches have settled. Process commit and working set include free pages.
        mib = 1024 * 1024
        tolerance = {"busy": 4*mib, "blocks": 5000, "gpu": 8*mib, "shared": 8*mib, "handles": 4}
        for key in ("private", "resident", "busy", "gpu", "shared", "blocks", "handles"):
            values = [r[key] for r in samples]
            print(visits[offset]["loop"], key, min(values), max(values), values[-1])
            if key in ("busy", "gpu", "blocks", "handles"):
                require(not all(a < b for a, b in zip(values, values[1:])), f"Steady growth in {key}")
            if len(samples) >= 30 and key in tolerance:
                tail = values[len(samples)//2:]
                delta = statistics.median(tail[-4:]) - statistics.median(tail[:4])
                require(delta <= tolerance[key], f"Loop {visits[offset]['loop']} grew {key} by {delta} after warm-up")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--home", action="store_true")
    parser.add_argument("--acoustics", action="store_true", help="Also probe every dungeon with spatial audio")
    parser.add_argument("--soak", action="store_true", help="Warm up both saves and alternate campaigns in one process")
    parser.add_argument("--loads", type=int, default=75,
                        help="Measured visits, minimum 25. Use at least 60 for the late growth checks.")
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
        if args.acoustics:
            require(os.getenv("DC2_TEST_SPATIAL_AUDIO") in {"1", "2"}, "Choose spatial mode 1 or 2")
            # Use ordinary floors that reach field control without a story trigger.
            for stage, floor in enumerate((2, 4, 4, 4, 3, 4, 4)):
                play, _ = launch(root, data, f"acoustic-{stage}", f"dungeon:{stage}:{floor}")
                require((play["loop"], play["map"], play["floor"]) == (2, stage, floor),
                        f"Wrong acoustic destination {stage}")
            print("PASS all seven dungeon environments")
        if args.soak:
            require(args.loads >= 25, "Use at least 25 measured visits")
            launch(root, data, "soak", "title", slots, home=expected, count=args.loads + 2)
        if args.home:
            for device in ("controller", "mouse"):
                launch(root, data, device, "title", slots, home=expected)
            launch(root, data, "close-return", "title", slots, shutdown="close-return", home=expected)
            launch(root, data, "exit-flag", "title", slots, home=expected)
        if args.sessions:
            print("PASS single shutdown on gameplay close in A and B")


if __name__ == "__main__":
    main()
