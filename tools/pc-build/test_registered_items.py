"""Cold-launch the public Forge pack in a private stage. Never write the source profile."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from test_cold_campaigns import launch, require

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("build", "data", "sdk"):
        parser.add_argument("--" + key, type=Path, required=True)
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix="forge-", dir=args.build.resolve()))
    print(root, flush=True)
    data = root / "data.zip"
    os.link(args.data.resolve(), data)
    shutil.copyfile(args.data.with_name("data.json"), root / "data.json")
    mods = root / "GeoraMod"
    shutil.copytree(args.sdk / "examples/forge", mods / "forge")

    def mount(enabled):
        (mods / "mods.json").write_text(json.dumps(dict(schema_version=1, load_order=["forge"] if enabled else [])))

    mount(True)
    _, files = launch(root, data, "seed", "town:0")
    key = next(iter(files))
    saved = json.loads(files[key])
    progress = saved["pc"]["progression"]["data"]
    require(len(progress.get("georamod_starters", {})) == 4, "Starter grants failed")
    require(len(progress["georamod_inventory"]) == 4, "Missing stable bindings")
    seed = root / "original.json"
    seed.write_bytes(files[key])
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for var in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        (root / var).mkdir()
        env[var] = str(root / var)
    env.update(DC2_TEST_FORGE_SEED=str(seed),
               DC2_GAME_SRC=str(Path(__file__).resolve().parents[2] / "game/src"))
    with (root / "roundtrip.log").open("w") as log:
        subprocess.run([root.parent / "darkchronicle_tests.exe",
                        "--gtest_filter=NativeGame.GeoraModForgeCampaign"],
                       env=env, cwd=root, stdout=log, stderr=subprocess.STDOUT, timeout=60, check=True)
    equipped = (root / "equipped.json").read_bytes()
    disabled = (root / "disabled.json").read_bytes()
    restored = (root / "restored.json").read_bytes()
    require(equipped == restored, "Changed slot after disabled save")
    for name, enabled, slot, expected in [
            ("equipped", True, equipped, 5100), ("missing", False, equipped, 0),
            ("absent", False, disabled, 0), ("returned", True, disabled, 5100)]:
        mount(enabled)
        play, _ = launch(root, data, name, "title", {key: slot}, key)
        require(play["melee"] == expected, "Incorrect equipped weapon")
    print("PASS registered items, equipped gear, disabled resave and restoration")

if __name__ == "__main__":
    main()
