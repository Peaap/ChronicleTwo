"""Build the GeoraMod SDK examples and exercise only disposable Windows profiles."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from test_cold_campaigns import launch
from test_profile_home import run, check

REPO = Path(__file__).resolve().parents[2]


def linux(path):
    return "/mnt/" + path.drive[0].lower() + path.as_posix()[2:]


def compile_dll(args, source, dest, *defines, cpp=False):
    language = ["-x", "c++", "-std=c++20", "-fno-exceptions", "-fno-rtti"] if cpp else ["-std=c11"]
    subprocess.run(["wsl.exe", "-d", args.distro, "--exec", "bash", "-lc",
                    'exec "$HOME/ct-pre/llvm/bin/x86_64-w64-mingw32-clang" "$@"', "build",
                    "-shared", *language, "-Wall", "-Wextra", "-Werror", "-O2",
                    "-I", linux(REPO / "game/include"), linux(source), *defines, "-o", linux(dest)],
                   check=True, timeout=60)
    return dest


def install(root, dll, *, reward=False, name=None):
    folder = root / "native-plugins"
    folder.mkdir(exist_ok=True, parents=True)
    name = name or dll.stem
    shutil.copyfile(dll, folder / (name + ".dll"))
    return dict(id=name, enabled=True, abi=1, allow_reward=reward,
                sha256=hashlib.sha256(dll.read_bytes()).hexdigest())


def manifest(root, *entries):
    (root / "native-plugins.json").write_text(json.dumps(dict(schema_version=1, plugins=entries)))


def commands(root, build, probe):
    for directory in ("writer", "readonly"):
        profile = root / directory
        manifest(profile, install(profile, probe, reward=directory == "writer"))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        (root / key).mkdir()
        env[key] = str(root / key)
    env.update(DC2_GAME_SRC=str(REPO / "game/src"), DC2_TEST_NATIVE_PLUGINS=str(root))
    path = root / "commands.log"
    with path.open("wb") as log:
        proc = subprocess.run([build / "darkchronicle_tests.exe", "--gtest_filter=NativePluginIntegration.*"],
                              env=env, cwd=root, stdout=log, stderr=subprocess.STDOUT, timeout=60)
    text = path.read_text(errors="replace")
    check(proc.returncode == 0 and "[  PASSED  ] 1 test" in text, f"Command test failed, see {path}")
    for kind, status, expected in [(1, 2, 2), (3, 2, 3), (3, 1, 1), (3, 3, 2), (3, 4, 1), (3, 5, 1),
                                   (3, 6, 64), (6, 2, 2), (6, 1, 1), (13, 2, 2)]:
        marker = f"probe: request {kind} status {status}"
        check(text.count(marker) == expected, f"Unexpected {marker} count in {path}")
    print("PASS deferred grants, denial, queue bound, cancellation, full bag and recursion", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--distro", default="Ubuntu-24.04")
    parser.add_argument("--soak", action="store_true", help="Two warmup visits and 75 measured visits with both DLLs")
    args = parser.parse_args()
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="r10-", dir=build))
    print(root, flush=True)
    data = root / "data.zip"
    os.link(args.data.resolve(), data)
    shutil.copyfile(args.data.with_name("data.json"), root / "data.json")
    fixture = REPO / "tools/pc-build/fixtures/native_plugin.c"
    probe = compile_dll(args, fixture, root / "probe.dll")
    bad = compile_dll(args, fixture, root / "bad.dll", "-DBAD_ABI")
    journal = compile_dll(args, REPO / "examples/native-plugins/field_journal.c", root / "field_journal.dll")
    commands(root, build, probe)

    def pair(profile):
        manifest(profile, install(profile, journal), install(profile, probe))

    def invalid(profile):
        good = install(profile, journal)
        changed = install(profile, probe)
        manifest(profile, good, dict(changed, sha256="0"*64), dict(good, id="../outside"),
                 dict(good, id="absent"), dict(good, id="unsupported", abi=2), good,
                 dict(install(profile, probe, name="disabled"), enabled=False), install(profile, bad),
                 dict(good, id="typo", allow_reward="false"))

    def broken(profile):
        install(profile, probe)
        (profile / "native-plugins.json").write_text('{"plugins":[')

    menu = ["down"]*5 + ["cross", "r1"]  # GeoraMod is the sixth Home entry.
    # A mounted counter pack cannot nominate libraries, even when it carries a matching config.
    mixed = root / "mixed"
    packs = mixed / "GeoraMod"
    tracker = packs / "Tracker"
    manifest(tracker, install(tracker, probe))
    (tracker / "chronicle.mod.json").write_text(json.dumps(dict(
        api=1, id="tracker", version=1, capability="event_counter", event="floor_clear", counter="clears")))
    (packs / "mods.json").write_text(json.dumps(dict(schema_version=1, load_order=["Tracker"])))
    os.link(data, mixed / "data.zip")
    shutil.copyfile(root / "data.json", mixed / "data.json")
    cpp = compile_dll(args, REPO / "examples/native-plugins/field_journal.c", root / "cpp.dll", cpp=True)

    def mixed_profile(profile):
        install(profile, probe)  # A loose DLL in the profile also needs explicit opt-in.
        manifest(profile, install(profile, cpp, name="field_journal"))

    folder = run(build, mixed / "data.zip", menu + ["cross"], "mixed", phase="r10",
                 plugin_fixture=mixed_profile)
    log = (folder / "run.log").read_text(errors="replace")
    check("mods: enabled=1 disabled=0 safe=0" in log and "probe:" not in log and
          "field_journal   Active" in log and "journal: shutdown" in log, f"Mixed profile failed in {folder}")
    print("PASS C++ ABI and separation of packs, unlisted DLLs and trusted plugins", flush=True)

    for case, setup in [("invalid", invalid), ("safe", pair), ("broken", broken)]:
        folder = run(build, data, menu, case, safe_mode=case == "safe", phase="r10",
                     size="1280x720", plugin_fixture=setup)
        log = (folder / "run.log").read_text(errors="replace")
        if case == "invalid":
            for marker in ("DLL changed", "Invalid plugin ID", "Missing, linked", "Unsupported ABI",
                           "Duplicate ID", "Disabled", "Wrong ABI", "Invalid reward permission", "Read only"):
                check(marker in log, f"Missing {marker} in {folder}")
            check(log.count("probe: init") == 1, "Only the intentionally incompatible DLL should initialize")
        else:
            check("probe:" not in log and "journal:" not in log, "Unexpected execution")
            if case == "broken":
                check("Check native-plugins.json" in log, "No parse warning")
    print("PASS loader validation and safe mode", flush=True)

    slots, expected = {}, {}
    for label, jump in [("A", "dungeon:1:4"), ("B", "town:0")]:
        _, files = launch(root, data, "create-" + label, jump)
        filename = f"BESCES-51190dkcl{len(slots)}.json"
        slots[filename] = next(iter(files.values()))
        expected[filename], _ = launch(root, data, label, "title", slots, filename)
    name, visits = ("soak", 77) if args.soak else ("controller", 3)
    launch(root, data, name, "title", slots, home=expected, plugin_fixture=pair, count=visits)
    log = (root / name / "run.log").read_text(errors="replace")
    check(log.count("probe: init") == 1 and log.count("journal: dungeon") == visits//2 + 1 and
          log.count("journal: town") == visits//2 and log.count("journal: leave") == visits and
          log.count("probe: begin") == log.count("probe: end") == visits, "Unbalanced mode lifecycle")
    check(log.count("journal: stage") == visits//2 + 1 and log.count("journal: floor exit") >= visits//2,
          "Missing dungeon events")
    check(log.index("journal: dungeon") < log.index("probe: begin") and
          log.index("probe: shutdown") < log.index("journal: shutdown"), "Plugin order")
    print("PASS two DLLs, dungeon/town/dungeon, save isolation and reverse shutdown")


if __name__ == "__main__":
    main()
