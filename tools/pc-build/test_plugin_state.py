"""R17.2 state reader parity in disposable native and Wasm profiles."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import tempfile

from test_cold_campaigns import launch, require
from test_native_plugins import REPO, compile_dll, install, manifest
from test_wasm import guest, invoke, wasm, STATE

FIELDS = ("loop", "map", "floor", "character", "money", "melee", "ranged", "repairs")


def verify(profile, expected):
    log = (profile / "run.log").read_text(errors="replace")
    require("reader: unexpected" not in log and "disabled reader" not in log, "Bad page or reader fault")
    poses = re.findall(r"reader: actor=\d+ position=\([-0-9., ]+\) yaw=[-0-9.]+", log)
    require(len(poses) == len(expected), f"Missing player pose in {profile}")
    reads = [list(map(int, re.findall(r"=(-?\d+)", line)))
             for line in log.splitlines() if "plugins: reader: mode=" in line]
    wanted = [[visit[key] for key in FIELDS] for visit in expected]
    require(reads == wanted, f"Native reads {reads}, host {wanted}, see {profile}")
    words = json.loads((profile / STATE).read_text())["reader_wasm"]
    require(words == [n & 0xffffffff for n in wanted[-1]], f"Wasm read {words}, host {wanted[-1]}")
    require(log.count("journal: shutdown") == 1, "Existing DLL did not shut down normally")


def stress(args, root, module, journal):
    bad, full = root / "bad", root / "stress"
    probe = REPO / "tools/pc-build/fixtures/state_probe.c"
    entries = [dict(install(bad, journal), read_state=True),
               wasm(bad, "flag", module, read_state="true")]
    for i in range(1, 5):
        broken = guest(args, root / f"bad{i}.wasm", probe, f"-DPROBE={i}")
        entries.append(wasm(bad, f"bad{i}", broken, read_state=True))
    manifest(bad, *entries)
    writer = guest(args, root / "probe.wasm", probe)
    manifest(full, wasm(full, "probe", writer, read_state=True, allow_reward=True),
             *(wasm(full, f"reader{i}", module, read_state=True) for i in range(31)))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        env[key] = str(root)
    env["DC2_TEST_STATE_READERS"] = str(root)
    log = invoke(root, [args.build.resolve() / "darkchronicle_tests.exe",
                        "--gtest_filter=PluginStateIntegration.*"], env, "stress.log")
    require("1 test." in log and "SKIPPED" not in log, "Missing integration test")
    words = json.loads((full / STATE).read_text())
    require(words.pop("probe") == [0, 600, 0, 0, 0, 0, 0, 0], "Leaked write or incorrect page count")
    require(len(words) == 31 and all(w[4] == 120 and w[7] == 532 for w in words.values()),
            "Incomplete final state for full inventory")
    print("PASS 6 invalid readers rejected, 32 modules, 120 full-inventory updates, no writes", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--distro", default="Ubuntu-24.04")
    parser.add_argument("--clang", default="clang")
    parser.add_argument("--stress-only", action="store_true")
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix="state-", dir=args.build.resolve()))
    print(root, flush=True)
    data = root / "data.zip"
    os.link(args.data.resolve(), data)
    shutil.copyfile(args.data.with_name("data.json"), root / "data.json")
    examples = REPO / "examples/native-plugins"
    source = examples / "field_reader.c"
    dll = compile_dll(args, source, root / "field_reader.dll")
    module = guest(args, root / "reader_wasm.wasm", source)
    journal = compile_dll(args, examples / "field_journal.c", root / "field_journal.dll")
    stress(args, root, module, journal)
    if args.stress_only:
        return

    def setup(profile):
        manifest(profile, dict(install(profile, dll), read_state=True),
                 dict(wasm(profile, "reader_wasm", module), read_state=True), install(profile, journal))

    slots, expected = {}, {}
    for name, jump in (("A", "dungeon:1:4"), ("B", "town:0")):
        _, files = launch(root, data, "create-" + name, jump)
        key = f"BESCES-51190dkcl{len(slots)}.json"
        slots[key] = next(iter(files.values()))
        # Compare against a separate launch without any readers.
        base, _ = launch(root, data, "base-" + name, "title", slots, key)
        actual, _ = launch(root, data, name, "title", slots, key, plugin_fixture=setup)
        require(all(base[k] == actual[k] for k in FIELDS), "Readers changed campaign results")
        verify(root / name, [base])
        expected[key] = base
        print(f"PASS {name} host, DLL and Wasm match with unchanged save", flush=True)
    launch(root, data, "controller", "title", slots, home=expected, plugin_fixture=setup)
    a, b = expected.values()
    verify(root / "controller", [a, b, a])
    print("PASS dungeon to Home to town to Home to dungeon, no save changes")


if __name__ == "__main__":
    main()
