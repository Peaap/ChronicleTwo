"""Replay native Home through the three input paths on four actual render targets."""
import argparse
import mmap
import re
import uuid
from pathlib import Path
from test_profile_home import check, run


def pointer(width):
    # All outputs are 360 pixels high. Each scripted delta lasts four ticks.
    x = y = 0
    actions = []

    def click(target_x, target_y):
        nonlocal x, y
        tx, ty = round(target_x / 4), round(target_y / 4)
        actions.extend([f"mouse:{tx-x},{ty-y}", "mouse1"])
        x, y = tx, ty

    right = width * 4 / 9 - 98
    for row in range(1, 8):
        click(right, (row - 3.5) * 33.75 - 7.5)
        if row == 1:
            click(0, -10)  # broken save must leave the picker open
        actions.append("mouse2")
    click(-width * 4 / 9 + 70, 142)
    for row in range(3):
        click(0, (row - 2) * 31.5 - 4)  # Five rows including Developer Mode and Back
        if row == 1:
            click(0, 116)  # next page
        actions.append("mouse2")
    actions.append("mouse2")
    click(right, -126)
    return actions


def buttons(keyboard):
    pad = []
    for row in range(1, 8):
        pad.extend(["down", "cross"])
        if row == 1:
            pad.append("cross")
        pad.append("circle")
    pad.extend("left cross cross circle down cross down cross circle down cross circle circle right".split())
    pad.extend(["up"] * 7 + ["cross"])
    if keyboard:
        keys = {"cross": "Space", "circle": "Escape"}
        return ["key:" + keys.get(key, key.title()) for key in pad]
    return pad


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    args = parser.parse_args()
    pages = ("main load main extras main settings main gameplay main profile main mods main "
             "information updates information notes information credits information main").split()
    for device in ("controller", "keyboard", "mouse"):
        for width in (640, 576, 840, 1280):
            size = f"{width}x360"
            keys = pointer(width) if device == "mouse" else buttons(device == "keyboard")
            root = run(args.build.resolve(), args.data.resolve(), keys + [""] * 8, device,
                       phase="r6-" + size, size=size, invalid=True)
            log = (root / "run.log").read_text(errors="replace")
            actual = re.findall(r"home: page=(\w+)", log)
            check(actual == pages and "home: unlocks=0" in log, f"{device} {size} visited {actual}")
            for marker in ("unavailable slot ignored", "quit dialog", "new game"):
                check(f"home: {marker}" in log, f"{device} {size} missed {marker}")
            check(re.search(r"home: document offset=[1-9]", log), "Next did not advance the release notes")
            check((root / "saves/saves/BESCES-51190dkcl0.json").read_bytes() == b'{"interrupted":',
                  "Broken save changed")
            print("PASS", device, size, flush=True)

    # Simulate the launcher's offer without an installer or network connection.
    name = "Local\\ChronicleTwo.Update." + uuid.uuid4().hex
    with mmap.mmap(-1, 64, tagname=name) as packet:
        packet.write(b"\x01\0\0\0" + b"0.9.9-preview.1\0")
        root = run(args.build.resolve(), args.data.resolve(), "left cross cross left cross circle circle circle".split(),
                   "offer", phase="r6", update_session=name)
        log = (root / "run.log").read_text(errors="replace")
        check(packet[0] == 1 and re.findall(r"home: page=(\w+)", log) ==
              ["main", "information", "updates", "information", "main"], "Cancel changed the update offer")
        print("PASS offline update offer and cancellation")
    root = run(args.build.resolve(), args.data.resolve(), ["down"] * 7 + ["cross", "right", "cross"],
               "quit", phase="r6")
    log = (root / "run.log").read_text(errors="replace")
    check(log.count("session: title quit confirmed") == 1 and log.count("host: stopped window") == 1,
          "Expected one confirmed exit")
    print("PASS confirmed exit")


if __name__ == "__main__":
    main()
