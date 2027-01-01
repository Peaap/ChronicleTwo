"""Run a single public cue plugin through both hosts and pack formats in disposable profiles."""
import argparse
import io
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path
import tempfile
import wave
from zipfile import ZIP_STORED, ZipFile

from test_native_plugins import REPO, compile_dll, install, manifest
from test_wasm import guest, invoke, wasm
from test_profile_home import check, run


def preview(build, data, root, recording):
    # Mirror an existing line so Home must resolve two distinct VFS references.
    # Only the disposable test directory gets a load order.
    mirror = root / "preview"
    packs = mirror / "GeoraMod"
    packs.mkdir(parents=True)
    os.link(data, mirror / "data.zip")
    shutil.copyfile(data.with_name("data.json"), mirror / "data.json")
    with ZipFile(data) as original:
        line = next(path for path in original.namelist() if path.startswith("sound/") and path.endswith(".wav"))
    with ZipFile(packs / "Audio.zip", "w", compression=ZIP_STORED) as archive:
        archive.writestr(line, recording)
    order = packs / "mods.json"
    order.write_text(json.dumps(dict(schema_version=1, load_order=["Audio.zip"])))
    before = order.read_bytes()
    actions = ["down"]*6 + ["cross", "start"] + [""]*12 + ["down"]*4
    actions += ["cross", "cross", "cross", "", "down", "cross", "", "circle"]
    profile = run(build, mirror / "data.zip", actions, "listen", phase="a7", size="1280x720")
    log = (profile / "run.log").read_text(errors="replace")
    events = [s.split("GeoraMod: audio preview ")[1] for s in log.splitlines() if "GeoraMod: audio preview " in s]
    check(events == ["pack", "stopped", "original", "stopped"], f"Incorrect preview lifecycle {events}")
    check(order.read_bytes() == before, "Preview changed load order")
    print("PASS Home recording comparison and cleanup", flush=True)


def sequences(build, data, root, recording, env, sdk):
    """Discover the floor's actual sequences, then replay with a damaged higher priority pack."""
    mirror = root / "sequences"
    packs = mirror / "GeoraMod"
    packs.mkdir(parents=True)
    os.link(data, mirror / "data.zip")
    shutil.copyfile(data.with_name("data.json"), mirror / "data.json")

    def launch(name, **extra):
        run_dir = mirror / name
        (run_dir / "saves").mkdir(parents=True)
        return invoke(run_dir, [build / "darkchronicle-raster-build.exe", "--offscreen", "--window", "640x360",
                      "--log-level", "info,kazarov=debug", "--jump", "dungeon:1:4", "--fast-load",
                      "--run-dir", run_dir, "--save", run_dir / "saves", "--data", mirror / "data.zip",
                      "--seed", "1234", "--frames", "450", "--skip-events", "--invincible"],
                      dict(env, DC2_AUDIO_TRACE="1", DC2_NATIVE_60="1", SDL_AUDIO_DRIVER="dummy", **extra), "run.log")

    base = launch("original")
    paths = set(re.findall(r"SQ_Play PORT=.*? path=(snd2/(?:env|bgm)/\S+\.json)", base))
    check({p.split("/")[1] for p in paths} == {"env", "bgm"}, "Missing original music or ambience trace")
    # Include one real bank target whose loop fits our generated two-second WAV.
    with ZipFile(data) as original:
        samples = set(re.findall(r"Bank sample <- data\.zip!(snd2/\S+\.sound/samples/\S+\.wav)", base))
        banks = sorted({s.split("/samples/")[0] + "/bank.json" for s in samples})
        target = next(s["wav"] for bank in banks for s in json.loads(original.read(bank))["vags"]
                      if s and s["wav"] in samples and 0 < s["loop_end"] <= 96000)
    source = root / "recordings"
    (source / target).parent.mkdir(parents=True)
    (source / target).write_bytes(recording)
    for path in paths:
        bus = "music" if path.startswith("snd2/bgm/") else "ambience"
        relative = Path("audio", bus, path).with_suffix(".wav")
        for folder, content in ((source, recording), (packs / "Broken", b"bad WAV")):
            (folder / relative).parent.mkdir(parents=True, exist_ok=True)
            (folder / relative).write_bytes(content)
    archive = packs / "Score.zip"
    if sdk:
        subprocess.run([sys.executable, sdk / "tools/audio_pack.py", source, archive], check=True, timeout=15)
    else:
        with ZipFile(archive, "w", compression=ZIP_STORED) as out:
            for file in source.rglob("*.wav"):
                out.write(file, file.relative_to(source).as_posix())
    (packs / "mods.json").write_text(json.dumps(dict(schema_version=1, load_order=["Score.zip", "Broken"])))
    active = launch("active")
    check(f"Bank sample <- Score.zip!{target}" in active, "Bank sample override missing")
    for path in paths:
        check(any(f"GeoraMod sequence {path} <-" in line and "Score.zip" in line
                  for line in active.splitlines()), f"Override not playing for {path} in {mirror}")
    check("GeoraMod audio: skipping" in active and "Broken" in active, "Bad pack was not attempted")
    disabled = launch("disabled", DC2_DISABLE_MODS="1")
    check("GeoraMod sequence " not in disabled and all(p in disabled for p in paths)
          and f"Bank sample <- data.zip!{target}" in disabled, "Disable failed")
    print("PASS dungeon music, ambience and bank sample, fallback and safe mode", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--data", type=Path, help="data.zip on the build volume for Home and dungeon replays")
    parser.add_argument("--sdk", type=Path, help="GeoraMod checkout for the public ZIP builder")
    parser.add_argument("--distro", default="Ubuntu-24.04")
    parser.add_argument("--clang", default="clang")
    args = parser.parse_args()
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="audio-sdk-", dir=build))
    print(root, flush=True)
    source = REPO / "examples/native-plugins/field_tone.c"
    dll = compile_dll(args, source, root / "field_tone.dll")
    module = guest(args, root / "field_tone.wasm", source)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        (root / key).mkdir()
        env[key] = str(root / key)
    sound = io.BytesIO()
    with wave.open(sound, "wb") as out:
        out.setparams((1, 2, 48000, 0, "NONE", ""))
        out.writeframes(b"\x00\x20" * 64)
    cues = dict(schema_version=1, cues=[dict(id=1, file="loop.wav", bus="ambience", loop=True)])
    files = {"audio/field_tone/cues.json": json.dumps(cues).encode(), "audio/field_tone/loop.wav": sound.getvalue()}
    for kind in ("native", "wasm"):
        for name in ("content", "content.zip"):
            profile = root / kind / name
            (profile / "data").mkdir(parents=True)
            (profile / "data/marker.txt").write_text("audio test")
            packs = profile / "GeoraMod"
            packs.mkdir()
            (packs / "mods.json").write_text(json.dumps(dict(schema_version=1, load_order=[name])))
            if name.endswith(".zip"):
                with ZipFile(packs / name, "w", compression=ZIP_STORED) as archive:
                    for path, data in files.items():
                        archive.writestr(path, data)
            else:
                for path, data in files.items():
                    dest = packs / name / path
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    dest.write_bytes(data)
            manifest(profile, install(profile, dll) if kind == "native" else wasm(profile, "field_tone", module))
            log = invoke(profile, [build / "darkchronicle_tests.exe", "--gtest_filter=AudioAssetsTest.GeoraModExternalCuePlugin"],
                         dict(env, DC2_TEST_AUDIO_PLUGIN=str(profile), SDL_AUDIO_DRIVER="dummy"), "audio.log")
            check("[  PASSED  ] 1 test" in log, log[-800:])
            print(f"PASS {kind} {name} 20 enter, update, exit and retire cycles", flush=True)
    if args.data:
        with io.BytesIO() as clip:
            with wave.open(clip, "wb") as out:
                out.setparams((1, 2, 48000, 0, "NONE", ""))
                out.writeframes(b"\x00\x02\x00\xfe" * 48000)
            preview(build, args.data.resolve(), root, clip.getvalue())
            sequences(build, args.data.resolve(), root, clip.getvalue(), env, args.sdk)


if __name__ == "__main__":
    main()
