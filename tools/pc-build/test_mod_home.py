"""Exercise native mod ordering on isolated, disposable content and real title uploads."""
import argparse
import json
import os
from pathlib import Path
import tempfile
import zipfile

from test_profile_home import check, run


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True, help="Converted data.zip on the build volume")
    args = parser.parse_args()
    build = args.build.resolve()
    scratch = Path(tempfile.mkdtemp(prefix="r5-mount-", dir=build))
    # Expose only the immutable base archive to the game. Never write to its actual sibling datapacks.
    data = scratch / "data.zip"
    os.link(args.data.resolve(), data)
    (scratch / "data.json").write_bytes(args.data.with_name("data.json").read_bytes())
    packs = scratch / "GeoraMod"
    path = "textures/map/s/s19/s19_0.png"
    loose = packs / "Forest" / path
    loose.parent.mkdir(parents=True)
    with zipfile.ZipFile(data) as base:
        png = base.read(next(n for n in base.namelist() if n.lower() == path))
    loose.write_bytes(png)
    with zipfile.ZipFile(packs / "Ocean.zip", "w", zipfile.ZIP_STORED) as archive:
        archive.writestr(path, png)
    config = packs / "mods.json"
    config.write_text(json.dumps({"schema_version": 1, "load_order": ["Forest", "Ocean.zip"], "future": 7}))

    def play(name, actions, safe=False):
        result = run(build, data, actions, name, phase="r5", safe_mode=safe)
        log = (result / "run.log").read_text(errors="replace")
        rows = (result / "saves/texture-uploads.jsonl").read_text().splitlines()
        owners = [json.loads(line)["pack"] for line in rows if json.loads(line).get("path") == path]
        print([s for s in log.splitlines() if s.startswith(("mods:", "home: mouse="))], owners, flush=True)
        return log, owners

    # Open via the actual Home button. Scroll over the settings panel without
    # clicking it first, then toggle the newly revealed first row and save.
    pointer = ["mouse:90,32", "mouse1", "mouse:-180,-56", "mouse1",
               "mouse:222,-2", "wheel:-1", "mouse1", "mouse:0,85", "mouse1"]
    with tempfile.TemporaryDirectory(dir=build) as local:
        # A pristine profile and no external packs keep the bundled rows stable.
        isolated = Path(local) / "data.zip"
        os.link(data, isolated)
        isolated.with_suffix(".json").write_bytes(data.with_suffix(".json").read_bytes())
        profile = run(build, isolated, pointer, "pointer", phase="r15", size="1280x720")
        saved = json.loads((profile / "balance.json").read_text())
        check(saved["georamod"]["Enhanced"] == {"easy_fishing": True}, "Mouse edited the wrong row")
        print("PASS mouse-only loader entry, panel scrolling, toggle and save", flush=True)

    mods = ["down"] * 5 + ["cross"]
    review = ["start"] + [""] * 10
    assets = mods + ["r1", "r1"]
    reorder = assets + ["right"] + review
    save = ["down", "down", "cross"]
    log, owners = play("order", reorder + ["down", "cross"])
    check("errors=0 conflicts=1" in log and owners == ["Ocean"], "Conflict preview or initial upload failed")
    log, owners = play("save", reorder + save)
    check("saved 2 packs" in log and owners == ["Ocean"], "Live mounts changed")
    expected = {"schema_version": 1, "load_order": ["Ocean.zip", "Forest"], "future": 7}
    check(json.loads(config.read_text()) == expected, "Wrong priority or lost fields")
    log, owners = play("uploads", mods + ["r1", "r1", "select"])
    check(owners == ["Forest"], "Winner did not change on restart")
    print("PASS conflict, deferred save and real renderer upload after restart")
    # Move from the Home button to the first drag handle, drag a row down,
    # then release before selecting the review action and saving.
    mouse = ["mouse:45,16","mouse1","r1","r1","mouse:-114,-35","drag:0,8",
             "mouse:55,41","mouse1"]
    log, owners = play("mouse", mouse + [""] * 10 + ["mouse:14,-35", "mouse1"])
    expected["load_order"].reverse()
    check("saved 2 packs" in log and owners == ["Forest"] and json.loads(config.read_text()) == expected,
          "Mouse priority edit failed")
    log, owners = play("safe", mods, safe=True)
    check("safe=1" in log and not owners and json.loads(config.read_text()) == expected, "Safe mode failed")
    (packs / "Ocean.zip").write_bytes(b"corrupt")
    log, owners = play("bad", mods + review + ["cross"])
    check("errors=1" in log and owners == ["Forest"], "Invalid archive did not leave healthy pack working")
    check(json.loads(config.read_text()) == expected, "Broken review changed order")
    log, owners = play("disable", mods + ["select","down","cross"] + review + save)
    check("saved 0 packs" in log and owners == ["Forest"], "Could not save disabled order")
    log, owners = play("clean", mods)
    check("enabled=0" in log and not owners, "Disabled packs still active")
    log, owners = play("enable", assets + ["square"] + review + save)
    check("saved 1 packs" in log and json.loads(config.read_text())["load_order"] == ["Forest"],
          "Could not enable the healthy pack independently")
    print("PASS mouse, safe mode, invalid archive, clean restart and re-enable")


if __name__ == "__main__":
    main()
