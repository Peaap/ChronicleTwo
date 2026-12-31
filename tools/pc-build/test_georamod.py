"""R11 Home replay. All profiles, content, DLLs and order files are disposable."""
import argparse
import json
import os
from pathlib import Path
import shutil
import tempfile
import zipfile

from test_native_plugins import compile_dll, install, manifest, REPO
from test_profile_home import check, run

DOWN = ["down"]
OK = ["cross"]
WAIT = [""] * 12
HOME = DOWN * 6 + OK


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--distro", default="Ubuntu-24.04")
    args = parser.parse_args()
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="r11-data-", dir=build))
    data = root / "data.zip"
    print(root, flush=True)
    os.link(args.data.resolve(), data)
    shutil.copyfile(args.data.with_name("data.json"), root / "data.json")
    legacy, mods = root / "datapacks", root / "GeoraMod"
    legacy.mkdir()
    path = "textures/map/s/s19/s19_0.png"
    with zipfile.ZipFile(data) as base:
        original = base.read(path)
        replacement = base.read("textures/map/s/s19/s19_1.png")
        check(original != replacement and original[16:24] == replacement[16:24], "Need distinct matching textures")
        table = "gameplay/menu/cfg7/wepdat.cfg.json"
        weapons = json.loads(base.read(table))
    weapons["weapons"][0]["status"][0] += 3
    weapons["weapons"][0]["durability"] += 4
    counter = dict(api=1, id="provider", version=2, capability="event_counter", event="floor_clear", counter="wins")
    with zipfile.ZipFile(legacy / "Art.zip", "w", zipfile.ZIP_STORED) as archive:
        archive.writestr(path, replacement)
        archive.writestr("chronicle.mod.json", json.dumps(dict(counter, id="consumer", requires={"provider": 2})))
    lower = legacy / "Rules"
    lower.mkdir()
    (lower / "chronicle.mod.json").write_text(json.dumps(counter))
    (lower / table).parent.mkdir(parents=True)
    (lower / table).write_text(json.dumps(weapons))
    order = dict(schema_version=1, load_order=["Rules", "Art.zip"], future=41)
    old = legacy / "datapacks.json"
    old.write_text(json.dumps(order))
    source = {p.relative_to(legacy): p.read_bytes() for p in legacy.rglob("*") if p.is_file()}

    def play(case, actions, fixture=None):
        profile = run(build, data, HOME + actions, case, phase="r11", size="1280x720", plugin_fixture=fixture)
        return profile, (profile / "run.log").read_text(errors="replace")

    def owners(profile):
        return [entry["pack"] for line in (profile / "saves/texture-uploads.jsonl").read_text().splitlines()
                if (entry := json.loads(line)).get("path") == path]

    profile, log = play("import", DOWN*6 + OK + DOWN + OK + WAIT)
    check("mods: enabled=0" in log and not owners(profile), "Legacy path was active")
    check(json.loads((mods / "mods.json").read_text()) == order, "Lost order or unknown fields")
    check({p.relative_to(legacy): p.read_bytes() for p in legacy.rglob("*") if p.is_file()} == source, "Legacy edited")
    old.write_text("{broken")
    review = DOWN + OK + WAIT
    profile, log = play("preview", review + DOWN*3 + OK + OK + WAIT)
    check(owners(profile) == ["Art"] and "errors=0" in log, "GeoraMod content not active")
    check("dependencies=1 assets=2 comparisons=1" in log, "Incorrect review counts")
    play("comparison", review + DOWN*4 + OK + OK)
    play("dependencies", review + DOWN*2 + OK + OK)
    (mods / "mods.json").write_text(json.dumps(dict(order, load_order=["Art.zip", "Rules"])))
    _, log = play("badorder", review + DOWN*2 + OK + OK)
    check("errors=1" in log and "dependencies=1" in log, "Invalid order was accepted")
    (mods / "mods.json").write_text(json.dumps(order))
    print("PASS migration, retired legacy folder, PNG, dependencies and item table", flush=True)

    journal = compile_dll(args, REPO / "examples/native-plugins/field_journal.c", root / "field_journal.dll")
    probe = compile_dll(args, REPO / "tools/pc-build/fixtures/native_plugin.c", root / "probe.dll")
    schema = json.loads((REPO / "examples/native-plugins/field_journal.settings.json").read_text())
    config = {"schema_version": 1, "future": 43, "plugins": {"field_journal": {"unknown": 7}}}

    def setup(profile, fields=schema, required=2):
        manifest(profile, dict(install(profile, probe), version=2),
                 dict(install(profile, journal), requires={"probe": required}, settings=fields))
        (profile / "georamod.json").write_text(json.dumps(config))

    edit = DOWN*5 + OK + OK
    change = ["right", "down", "right", "down", "cross"]
    profile, log = play("draft", edit + change + ["circle", "down", "cross"], setup)
    check(json.loads((profile / "georamod.json").read_text()) == config, "Discard wrote values")
    profile, log = play("settings", edit + change + DOWN*2 + OK, setup)
    check("journal settings: announce=1 quantity=1 supply=294" in log, "Defaults not used")
    config["plugins"]["field_journal"].update(announce=False, quantity=2, supply="Gun")
    check(json.loads((profile / "georamod.json").read_text()) == config, "Wrong values or lost fields")
    check(not json.loads((profile / "native-plugins.json").read_text())["plugins"][1]["allow_reward"], "Changed trust")
    _, log = play("reload", edit, setup)
    check("journal settings: announce=0 quantity=2 supply=298" in log, "Plugin did not receive stored values")
    _, log = play("missing", DOWN*4 + OK, lambda p: setup(p, required=3))
    check("Unmet plugin requirements" in log and "journal settings:" not in log, "Unmet native dependency ran")
    _, log = play("schema", DOWN*4 + OK, lambda p: setup(p, schema + schema))
    check("duplicate setting" in log and "journal settings:" not in log, "Invalid schema ran")
    print("PASS schema, save, discard, plugin callback, permission isolation and dependency rejection")


if __name__ == "__main__":
    main()
