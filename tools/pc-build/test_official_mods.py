"""Replay the first-party GeoraMod settings with isolated saves and capture real Home frames."""
import argparse
import json
import os
from pathlib import Path
import shutil
import tempfile
import zipfile

from test_profile_home import check, run


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--size", default="1280x720")
    args = parser.parse_args()
    build = args.build.resolve()
    gallery = Path(tempfile.mkdtemp(prefix="official-menus-", dir=build))
    print(gallery, flush=True)
    down, ok = ["down"], ["cross"]
    menu = down * 6 + ok
    with tempfile.TemporaryDirectory(dir=build) as folder:
        data = Path(folder) / "data.zip"
        os.link(args.data.resolve(), data)
        shutil.copyfile(args.data.with_name("data.json"), data.with_suffix(".json"))
        mods = data.parent / "GeoraMod"
        mods.mkdir()

        def play(name, actions, expected=None, safe=False, override=None, disabled=None):
            profile = run(build, data, actions, name, phase="r15", size=args.size, safe_mode=safe)
            doc = json.loads((profile / "balance.json").read_text())
            check(doc["preset"] == "Enhanced" and doc["future"] == 19, name + " legacy settings changed")
            check(doc.get("georamod", {}).get("Enhanced", {}) == (expected or {}), name + " " + str(doc))
            check((profile / "saves/saves/test.bin").read_bytes() == b"archive exactly as written",
                  name + " archive changed")
            check(doc.get("package_settings", {}) == (override or {}), name + " external profile")
            if disabled:
                check(doc["disabled_packages"]["Enhanced"][disabled], name + " switch failed")
            shutil.copyfile(profile / "screen.png", gallery / (name + ".png"))

        play("01-georamod", menu)
        fish = menu + down + ["triangle"]
        play("02-fishing", fish + ["down", "right", "down", "right"] + down*5 + ok,
             {"easy_fishing": True, "fast_fishing": True})
        play("03-discard", fish + ["down", "right", "circle", "down", "cross"])
        play("04-town", menu + ["triangle", "right", "down", "down", "cross"], {"town_run_percent": 50})
        play("05-stick", menu + ["128 255 128 128", "square"], disabled="fishing")
        play("06-browser", menu + ["l1"])
        play("07-settings", menu + ["l1", "l1", "r2", "down", "triangle"])
        play("08-filter", menu + ["square", "r3", "r3"], disabled="town-sprint")
        with zipfile.ZipFile(mods / "Travel.zip", "w", zipfile.ZIP_STORED) as archive:
            archive.writestr("chronicle.gameplay.json", json.dumps(
                {"schema_version": 1, "rules": {"town_run_percent": 15}}))
        (mods / "mods.json").write_text('{"schema_version":1,"load_order":["Travel.zip"]}')
        play("09-zip", menu + ["triangle", "right", "down", "down", "cross"],
             override={"Travel.zip": {"town_run_percent": 20}})
        play("10-locked", menu + ["down", "triangle", "right", "down", "down", "cross"])
        play("11-safe", menu + ["square", "triangle", "right", "down", "down", "cross"], safe=True)
        # Ship our source packages unaltered via both public distribution formats.
        packages = Path(__file__).resolve().parents[2] / "game/official-mods"
        for package in sorted(packages.iterdir()):
            if not package.is_dir():
                continue
            docs = (package / "chronicle.gameplay.json").read_bytes()
            with zipfile.ZipFile(mods / (package.name+".zip"), "w", zipfile.ZIP_STORED) as archive:
                archive.writestr("chronicle.gameplay.json", docs)
            shutil.copytree(package, mods / ("loose-"+package.name))
        sets = json.loads((packages.parent / "src/platform/balance-presets.json").read_bytes())["playsets"]
        for fmt, suffix, prefix in [("loose", "", "loose-"), ("zip", ".zip", "")]:
            for preset, names in sets.items():
                if preset in ("shared", "Custom"):
                    continue
                order = [prefix + key + suffix for key in sets["shared"]+names]
                (mods / "mods.json").write_text(json.dumps({"schema_version":1,"load_order":order}))
                case = fmt + "-" + preset
                profile = run(build, data, menu + ["start"] + [""]*30 + ["circle"], case,
                              phase="r15", size=args.size)
                log = (profile / "run.log").read_text(errors="replace")
                check(f"reviewed files={len(order)} png=0 errors=0 conflicts=0" in log, case + " public mount failed")
                shutil.copyfile(profile / "screen.png", gallery / (case+".png"))
    print("GeoraMod packages passed", gallery)


if __name__ == "__main__":
    main()
