"""Disposable world package integration replays."""
import argparse
import json
import os
import re
import statistics
import sys
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile


def run(args, root):
    mods = root / "GeoraMod"
    pack = mods / "porters"

    file = "chronicle.gameplay.json"
    spec = json.loads((args.sdk / "examples/porters" / file).read_bytes())


    def capture(name, target="town:10", controls="", frames=240, seed=1234, size="960x540", slot=None, **extra):
        folder = root / name
        folder.mkdir()
        env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
        for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
            (folder / key).mkdir()
            env[key] = str(folder / key)
        env.update(DC2_NATIVE_60="1", DC2_TRACE_NPCS="1", DC2_PERF_TICKS="1", SDL_AUDIO_DRIVER="dummy", **extra)
        (folder / "config.json").write_text(json.dumps({"game": {"autosave": False},
            "video": {"interpolation": False, "vsync": False}}))
        if pack.exists():
            (pack / file).write_text(json.dumps(spec))
        if slot:
            saves = folder/"saves/saves"
            saves.mkdir(parents=True)
            shutil.copyfile(slot,saves/"autosave.json")
            env["DC2_LAUNCH_SAVE"] = "autosave.json"
        (folder / "input").write_text(controls or "0\n")
        cmd = [args.build / "darkchronicle-raster-build.exe", "--offscreen", "--window", size,
               "--fast-load", "--skip-events", "--invincible", "--jump", target,
               "--run-dir", folder, "--save", folder / "saves", "--data", root / "data.zip",
               "--input", folder / "input", "--screenshot", folder / "scene.png",
               "--seed", str(seed), "--frames", str(frames), "--perf-seconds", "120"]
        (folder / "run.json").write_text(json.dumps(list(map(str, cmd))))
        with (folder / "run.log").open("w") as stream:
            subprocess.run(cmd, env=env, cwd=folder, check=True, timeout=120,
                           stdout=stream, stderr=subprocess.STDOUT)
        log = (folder / "run.log").read_text(errors="replace")
        if slot and (saves/"autosave.json").read_bytes() != slot.read_bytes():
            raise AssertionError("passenger fixture changed")
        print(name, [s for s in log.splitlines() if s.startswith(("world ", "lab ready"))][:6], flush=True)
        return log

    def verify(condition, what):
        if not condition:
            raise AssertionError(what)

    # Install the public example through the same offline path used by authors.
    catalog = args.sdk/"tools/catalog.py"
    subprocess.run([sys.executable, catalog, "index", root/"catalog", args.sdk/"examples/porters"], check=True)
    subprocess.run([sys.executable, catalog, "install", root/"catalog", mods, "porters"], check=True)
    for name, controls, result in (
        ("pad","100 cross\n105\n130 right\n136\n155 cross\n160\n","details"),
        ("keys","100 key:Space\n105\n130 key:Right\n136\n155 key:Space\n160\n","details"),
        ("stick","100 cross\n105\n130 255 128 128 128\n136\n155 cross\n160\n","details"),
        ("mouse","100 cross\n105\n140 mouse:130,185\n141\n155 mouse1\n160\n","details"),
        ("accept","100 cross\n105\n155 cross\n160\n","active")):
        log = capture(name, controls=controls)
        verify("world page porters:porter "+result in log, name)
    (mods/"porters.zip").unlink()
    pack.mkdir()
    world = spec["world"]
    world["floors"] = [dict(dungeon=d, floor=f, rooms=5, links=2, branches=3, healing=True)
                        for d,f in ((0,3),(1,1),(4,1))]
    for d in (0,1,4):
        for seed in (1234,4321,9768):
            log = capture(f"lab-{d}-{seed}", target=f"dungeon:{d}:1", frames=300,
                          seed=seed, DC2_DUNGEON_LAB="1")
            verify(re.search(r"world floor .*rooms=5 exits=[1-9]\d* attempt=\d+ custom=1", log)
                   and f"lab ready stage={d} rooms=5" in log, f"route {d} {seed}")
    scene = json.loads((args.sdk/"examples/blue-hour"/file).read_bytes())["world"]["scenes"][0]
    path = "80 128 0 128 128\n95\n"
    metrics = {}
    for name in ("base","effects","lights"):
        if name == "effects":
            world["scenes"] = [dict(map=scene["map"],emitters=scene["emitters"])]
        elif name == "lights":
            world["scenes"] = [scene]
        log = capture(name, controls=path, frames=860)
        if name != "base":
            verify(all(f"world effect tick={t} visible=32" in log for t in range(60,781,60)), "particle timing")
        times = [float(t) for t in re.findall(r"^perf tick \d+ update [\d.]+ busy ([\d.]+)",log,re.M)]
        verify(len(times)>=240, "too few measured frames")
        samples = sorted(times[-240:])
        metrics[name] = dict(median_ms=statistics.median(samples), p95_ms=samples[227],
                             sha256=hashlib.sha256((root/name/"scene.png").read_bytes()).hexdigest())
    verify(len({v["sha256"] for v in metrics.values()})==3, "matching captures")
    del world["scenes"]
    capture("reset", controls=path, frames=860)
    verify((root/"base/scene.png").read_bytes()==(root/"reset/scene.png").read_bytes(), "baseline restoration")
    (root/"metrics.json").write_text(json.dumps(metrics,indent=2))
    print(metrics, flush=True)
    del world["floors"]
    shutil.copyfile(args.actor, mods/"Expeditions.zip")
    (mods/"mods.json").write_text(json.dumps(dict(schema_version=1, load_order=["Expeditions","porters"],
                                                  party_provider="Expeditions")))
    for m in (18,120):
        train = capture(f"train{m}", target="title", frames=452, slot=args.trains/f"{m}.json",
                        controls="300 128 0 128 128\n319\n340 cross\n346\n")
        verify("loaded party policy ABI 1 (Wasm, pack)" in train and
               f"launcher: loaded autosave.json loop=1 map={m} " in train and
               "event = 1000" in train, "party train conversation")
    npc = spec["world"]["npcs"][0]
    del npc["villager"]
    npc["asset"] = "porter.rig"
    npc["pages"]["start"].update(clip="nod", expression="soft")
    manifest = root / file
    manifest.write_text(json.dumps(spec))
    subprocess.run([sys.executable, args.sdk/"tools/actor_pack.py", args.actor,
                    "chara/expedition.gltf", "porter.rig", manifest, mods/"actor.zip"], check=True)
    (mods/"mods.json").write_text(json.dumps(dict(schema_version=1, load_order=["actor"])))
    actor = capture("actor", controls="100 cross\n105\n")
    verify("world clip porters:porter nod" in actor and
           len(set(re.findall(r"npc frame start ([\d.]+)",actor)))>3, "animated actor")
    print("PASS world packages")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("build", "data", "sdk", "actor", "trains"):
        parser.add_argument("--" + key, type=lambda p: Path(p).resolve(), required=True)
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix="world-", dir=args.build))
    print(root, flush=True)
    shutil.copyfile(args.data.with_suffix(".json"), root / "data.json")
    os.link(args.data, root / "data.zip")
    try:
        run(args, root)
    finally:
        (root / "data.zip").unlink()
