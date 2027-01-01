"""Exercise shared settings and backup in native Home using an isolated offscreen run."""
import argparse
import json
import os
import re
from pathlib import Path
import subprocess
import tempfile
import zipfile


def check(condition, message):
    if not condition:
        raise RuntimeError(message)


def run(build, data, actions, name, *, safe_mode=False, phase="r4", tour_frames=0, idle_frames=0,
        size="640x360", invalid=False, update_session=None, plugin_fixture=None, catalog=None):
    root = Path(tempfile.mkdtemp(prefix=f"{phase}-{name}-", dir=build))
    print(root, flush=True)
    saves = root / "saves"
    slots = saves / "saves"
    slots.mkdir(parents=True)
    (saves / "home.fixture").touch()
    (saves / "cold.fixture").touch()
    (slots / "test.bin").write_bytes(b"archive exactly as written")
    if invalid:
        (slots / "BESCES-51190dkcl0.json").write_bytes(b'{"interrupted":')
    config = {"video": {"interpolation": False, "vsync": False},
              "audio": {"master_volume": 1.0, "unknown": 81},
              "game": {"skip_intro": True, "autosave": False}}
    (root / "config.json").write_text(json.dumps(config))
    (root / "launcher.json").write_text('{"language":1,"future":42}')
    (root / "balance.json").write_text('{"preset":"Enhanced","future":19}')
    schedule = root / "actions.input"
    enter = {"mouse": "mouse1", "keyboard": "key:Return"}.get(name, "start")
    presses = [(80 + 20 * i + (idle_frames if i else 0), key) for i, key in enumerate(actions)]
    def event(i, key):
        if key.startswith("drag:"):
            return f"{i} mouse1\n{i+2} mouse1 mouse:{key[5:]}\n{i+6} mouse1\n{i+8}\n"
        return f"{i} {key}\n{i+4}\n"
    schedule.write_text(f"40 {enter}\n44\n" + "".join(event(i, key) for i, key in presses))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        (root / key).mkdir()
        env[key] = str(root / key)
    env.update(DC2_NATIVE_HOME="1", DC2_NATIVE_60="1", SDL_AUDIO_DRIVER="dummy")
    if phase == "catalog":
        env["DC2_TRACE_BALANCE"] = "1"
    if catalog is None:
        env["DC2_CATALOG_OFFLINE"] = "1"
    elif catalog:
        env["DC2_MOD_CATALOG"] = catalog
    if update_session:
        env["DC2_UPDATE_SESSION"] = update_session
    if safe_mode:
        env["DC2_DISABLE_MODS"] = "1"
    if tour_frames:
        env["DC2_TITLE_VIEW"] = "cycle"
    cmd = [build / "darkchronicle-raster-build.exe", "--offscreen", "--window", size,
           "--jump", "title", "--fast-load", "--run-dir", root, "--save", saves, "--data", data,
           "--input", schedule, "--frames", str(tour_frames or 100 + 20 * len(actions) + idle_frames), "--seed", "1234",
           "--screenshot", root / "screen.png"]
    if plugin_fixture:
        plugin_fixture(root)
    with (root / "run.log").open("wb") as log:
        subprocess.run(cmd, env=env, cwd=build, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)
    return root


def check_tour(build, data):
    # The first shot is the original cave. Each return to it closes one lap.
    order = "m01 g01 f01 g02 f02 g03 f03 g04 f04 s12 s52 m05 s04 s02 s10 g05 s11 s21 s56 s20 s03 s19".split()
    root = run(build, data, [], "tour", tour_frames=2 * len(order) * 90 + 40)
    log = (root / "run.log").read_text(errors="replace")
    check("exhausted" not in log and "unavailable view" not in log, "Tour resource failure")
    shots = log.split("home: view=")[1:]
    check([shot.split()[0] for shot in shots] == order * 2, "Wrong tour order or incomplete loop")
    walking, passing = set(), set()
    populations = {}
    towns = {}
    for shot in shots:
        location = shot.split()[0]
        slots = {int(i) for i in re.findall(r"home: motion=(\d+)", shot)}
        models = set(re.findall(r" model=(\d+)", shot))
        count = int(re.search(r"visitors=(\d+)", shot)[1])
        props = int(re.search(r"props=(\d+)", shot)[1])
        if location in {"g01", "g02", "g03", "g04", "g05"}:
            check(props >= 5, f"Missing Georama scenery in {location}")
            if location == "g02":
                check(props == 4 + 5 + 4 + 5, "Missing scenery on a Balance Valley pillar")
                check({1, 2, 4, 5, 6, 7, 8, 9} <= slots, "Missing Balance Valley conversation group")
            check(towns.setdefault(location, props) == props, f"Scenery changed on return to {location}")
        else:
            check(props == 0, f"Unexpected Georama props in {location}")
        if shot.startswith("s19 "):
            check(count == 0 and "used=0" in shot and not slots, "Actors leaked into the cave")
            continue
        hour, sets = re.search(r"hour=([\d.]+) bands=(\d+)", shot).groups()
        if location in {"s04", "s52"}:
            check(int(sets) == 1 and float(hour) == 12, f"Lost fixed lighting in {location}")
        elif location != "f01":  # Jurak Mall directly selects its evening set
            check(int(sets) >= 4 and (17 <= float(hour) < 24 or float(hour) == 0),
                  f"Wrong evening lighting in {location}")
        minimum = 9 if location in {"m01", "g04", "s04", "s02", "g05"} else 5
        check({1, 2} <= slots and count >= minimum, f"Only {count} visitors in {location}")
        check(len(models) == len(slots) == count, f"Duplicate model or inactive visitor in {location}")
        if location == "m01":
            check("17" in models, "Missing Palm Brinks walk rate reference")
        check(populations.setdefault(location, count) == count, f"Population changed in {location}")
        for slot in slots:
            samples = re.findall(rf"home: motion={slot} frame=([\d.]+) clip=(\d+) pos=([-\d.,]+)", shot)
            check(len(samples) == 4, f"Missing animation samples for {location} actor {slot}")
            frames, clips, positions = zip(*samples)
            check(len(set(frames)) > 1, f"Frozen actor {slot} in {location}")
            # Palm Brinks model 17 is mid-walk at ticks 30 and 42. Its
            # 0.6-frame town step should advance 0.3 per field, even when
            # the test shortens the camera shot and walking route.
            if location == "m01" and re.search(rf"home: motion={slot} .* model=17\b", shot):
                advance = float(frames[2]) - float(frames[1])
                check(clips[1:3] == ("1", "1") and abs(advance - 3.6) < 0.02,
                      f"Unexpected Palm Brinks walk rate {advance} frames in 12 ticks")
            moved = len(set(positions)) > 1
            if moved:
                check("1" in clips, f"Actor {slot} slid without walking in {location}")
                walking.add(location)
            if slot == 3 or (slot > 3 and "1" in clips):
                check(moved, f"Stationary pedestrian in {location}")
                passing.add(location)
    check({"m01", "g01", "g02", "g03", "s02"} <= walking, f"Missing walks in tour {walking}")
    check({"g01", "g02", "m05"} <= passing, f"Missing passersby in tour {passing}")
    print(f"PASS walking in {len(walking)} locations, passing pedestrians in {len(passing)}")
    print(f"PASS distinct visitors per scene {populations}")
    print(f"PASS stable Georama scenery {towns}")
    saves = root / "saves" / "saves"
    check(list(saves.iterdir()) == [saves / "test.bin"] and
          (saves / "test.bin").read_bytes() == b"archive exactly as written", "Tour changed saves")
    print(f"PASS two title tours through {len(order)} maps with animated visitors")

    # Focus Continue, wait past the fade, wake with confirm, then move
    # down to Extras. A leaked wake press would enter the save picker.
    root = run(build, data, ["down", "cross", "down", "cross"], "wake", idle_frames=440)
    log = (root / "run.log").read_text(errors="replace")
    check("home: page=load" not in log and "home: page=extras" in log, "Wake changed Home selection")
    print("PASS idle wake preserved focus and did not activate Continue")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--tour", action="store_true", help="Also replay two accelerated scenery rotations")
    parser.add_argument("--data", type=Path, required=True)
    args = parser.parse_args()
    build, data = args.build.resolve(), args.data.resolve()
    if args.tour:
        check_tour(build, data)
    # Toggle V-Sync on the third graphics row, then edit master volume.
    settings = ["down"] * 3 + ["cross", "down", "down", "right", "r1", "left"]
    audio = run(build, data, settings, "audio")
    doc = json.loads((audio / "config.json").read_text())
    check(doc["audio"]["master_volume"] < 1 and doc["audio"]["unknown"] == 81, "Audio edit failed")
    check(doc["video"]["vsync"] and not doc["video"]["interpolation"], "Unexpected graphics settings")
    print("PASS Home graphics and audio", flush=True)
    # Four ticks per delta. Click Settings, the Audio tab and the left side of the volume control.
    mouse = run(build, data, ["mouse:45,-2", "mouse1", "mouse:-81,-13", "mouse1",
                              "mouse:47,-4", "mouse1"], "mouse")
    check(json.loads((mouse / "config.json").read_text())["audio"] == doc["audio"], "Audio settings differ")
    print("PASS mouse and controller saved identical audio settings", flush=True)
    actions = settings + ["circle", "down", "cross", "right", "down", "cross"]
    root = run(build, data, actions, "profile")
    rules = json.loads((root / "balance.json").read_text())
    check(rules == {"preset": "Enhanced", "future": 19}, "Profile changed balance")
    prefs = json.loads((root / "launcher.json").read_text())
    check(prefs == {"language": 2, "future": 42}, "Wrong language")
    archive, = (root / "backups").glob("*.zip")
    with zipfile.ZipFile(archive) as backup:
        check(backup.read("test.bin") == b"archive exactly as written", "Changed backup bytes")
    print("PASS preserved balance, language and backup")
    presence = ["down"] * 4 + ["cross"] + ["down"] * 3 + ["cross"]
    for enabled in (True, False):
        # Re-enter Profile to read the persisted selection before switching it off.
        path = run(build, data, presence, "discord-" + str(enabled))
        saved = json.loads((path / "launcher.json").read_text())
        check(saved == {"language": 1, "future": 42, "discord_enabled": enabled}, "Discord profile merge")
        presence += ["circle", "cross"] + ["down"] * 3 + ["cross"]
    print("PASS Discord preference on, reopen, off and preserve unknown fields")
    menu = ["down"] * 5 + ["cross", "up"]
    # Keep the deterministic input schedule independent of external package scan time.
    with tempfile.TemporaryDirectory(dir=build) as local:
        isolated = Path(local) / "data.zip"
        os.link(data, isolated)
        isolated.with_suffix(".json").write_bytes(data.with_suffix(".json").read_bytes())
        for direction, preset in [("left", "Custom"), ("right", "Original")]:
            changed = run(build, isolated, menu + [direction], preset)
            rules = json.loads((changed / "balance.json").read_text())
            check(rules["preset"] == preset and rules["future"] == 19, "GeoraMod preset change failed")
    print("PASS GeoraMod balance presets")


if __name__ == "__main__":
    main()
