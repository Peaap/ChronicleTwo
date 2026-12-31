"""R13 Windows integration. Only runs compiled test fixtures in disposable profiles."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import statistics
import subprocess
import tempfile

from test_native_plugins import REPO, compile_dll, install, linux, manifest
from test_profile_home import check, run as home
import test_developer as dev

FIX = REPO / "tools/pc-build/fixtures"
STATE = "georamod-wasm-state.json"


def guest(args, output, source, *defines):
    subprocess.run(["wsl.exe", "-d", args.distro, "--exec", args.clang,
                    "--target=wasm32", "-ffreestanding", "-Oz", "-nostdlib",
                    "-Wl,--no-entry,--strip-all,--initial-memory=65536,--max-memory=65536,-z,stack-size=8192",
                    "-I", linux(REPO / "game/include"), *defines, linux(source), "-o", linux(output)],
                   check=True, timeout=45)
    return output.read_bytes()


def wasm(root, name, data, **options):
    folder = root / "native-plugins"
    folder.mkdir(exist_ok=True, parents=True)
    (folder / (name + ".wasm")).write_bytes(data)
    return dict(id=name, runtime="wasm", enabled=True, abi=1, sha256=hashlib.sha256(data).hexdigest(), **options)


def invoke(root, cmd, env, log, timeout=35):
    with (root / log).open("wb") as stream:
        result = subprocess.run(cmd, cwd=cmd[0].parent, stdout=stream, stderr=subprocess.STDOUT, env=env, timeout=timeout)
    text = (root / log).read_text(errors="replace")
    check(not result.returncode, f"{log} failed {result.returncode}\n{text[-700:]}")
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=REPO.parent / "windows-native-build/R13-stage")
    parser.add_argument("--distro", default="Ubuntu-24.04")
    parser.add_argument("--clang", default="clang")
    parser.add_argument("--data", type=Path, help="Optional converted data.zip to run Dungeon Lab")
    args = parser.parse_args()
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="wasm-", dir=build))
    print(root, flush=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("LOCALAPPDATA", "APPDATA", "TEMP", "TMP"):
        (root / key).mkdir()
        env[key] = str(root / key)
    env.update(DC2_GAME_SRC=str(REPO / "game/src"), SDL_AUDIO_DRIVER="dummy", DC2_PLUGIN_PROFILE="1")
    test = build / "darkchronicle_tests.exe"

    def run(path, name, **overrides):
        log = invoke(root, [test, "--gtest_filter=NativeGame.GeoraModEvaluation"],
                     dict(env, DC2_TEST_WASM=str(path), **overrides), name + ".log")
        check("[  PASSED  ] 1 test" in log, log[-600:])
        return log

    probe = FIX / "wasm_probe.c"
    good = guest(args, root / "good.wasm", probe)
    bench = guest(args, root / "counter.wasm", FIX / "wasm_baseline.c")
    dll = compile_dll(args, FIX / "wasm_baseline.c", root / "baseline.dll")
    trial = root / "mixed"
    setting = dict(key="interval", type="int", min=1, max=20, default=3, label="Interval")
    specs = [wasm(trial, "observer", good, settings=[setting]),
             wasm(trial, "counter", bench, requires={"observer": 1}), install(trial, dll),
             wasm(trial, "missing", good, requires={"absent": 1}),
             wasm(trial, "changed", good) | {"sha256": "0"*64},
             wasm(trial, "truncated", good[:-1]), wasm(trial, "oversize", bytes(65537)),
             wasm(trial, "disabled", good) | {"enabled": False}]
    for kind in ("spin", "trap", "bounds", "grow"):
        specs.append(wasm(trial, kind, guest(args, root / (kind+".wasm"), probe, "-D"+kind.upper())))
    # Insert an import section or a start before any guest instruction can run.
    for name, extra in [("imports", b"\x02\x01\0"), ("start", b"\x08\x01\0")]:
        specs.append(wasm(trial, name, good[:8]+extra+good[8:]))
    mem = b"\x05\x04\x01\x01\x01\x01"
    check(mem in good, "Unexpected clang memory layout")
    specs.append(wasm(trial, "memory", good.replace(mem, mem[:-1]+b"\x02", 1)))
    example = guest(args, root / "trail.wasm", REPO / "examples/wasm/trail.c")
    specs.append(wasm(trial, "trail", example, settings=[setting]))
    manifest(trial, *specs)
    log = run(trial, "mixed")
    for marker in ("spin Wasm instruction limit", "trap Wasm trap", "bounds Wasm trap",
                   "grow Wasm / Read only active=1", "imports Wasm imports prohibited",
                   "start Wasm start prohibited", "memory Require one fixed", "missing Unmet",
                   "changed Wasm changed", "truncated Truncated", "oversize Missing", "disabled Disabled"):
        check("R13 "+marker in log, f"Missing {marker} in mixed.log")
    state = json.loads((trial / STATE).read_text())
    check(set(state) == {"observer", "counter", "grow", "trail"}, str(state))
    check(state["observer"][:6] == [38002, 0xffffffff, 63, 3, 1, 1], str(state))
    check(state["trail"][:2] == [1000, 0], "Read-only example")
    run(trial, "reload")
    state = json.loads((trial / STATE).read_text())
    check(state["observer"][:6] == [76004, 0xffffffff, 63, 4, 2, 2], str(state))
    damaged = root / "damaged"
    manifest(damaged, install(damaged, dll), wasm(damaged, "counter", bench))
    (damaged / STATE).write_bytes(b'{"counter":[')
    check("counter Check georamod-wasm-state.json" in run(damaged, "corrupt")
          and (damaged / STATE).read_bytes() == b'{"counter":[', "Malformed state overwritten")
    print("PASS 38 events, settings, dependencies, state reload, traps and budgets", flush=True)
    recovery = root / "recovery"
    manifest(recovery, install(recovery, dll), wasm(recovery, "counter", bench))
    log = run(recovery, "recovery", DC2_DISABLE_WASM="1")
    check("R13 counter Wasm disabled by environment active=0" in log and
          not (recovery / STATE).exists(), "Wasm-only recovery did not bypass guests")
    print("PASS Wasm-only recovery keeps the DLL running", flush=True)
    # Exercise the shared pool at the manifest limit. Leave a healthy counter
    # running after every other guest hits its budget on the mode-begin event.
    spin = (root / "spin.wasm").read_bytes()
    for name, healthy in (("capacity", 32), ("isolated", 1)):
        profile = root / name
        manifest(profile, *(wasm(profile, f"trial{i}", bench if i < healthy else spin)
                            for i in range(32)))
        log = run(profile, name)
        saved = json.loads((profile / STATE).read_text())
        check(log.count("Wasm instruction limit active=0") == 32 - healthy and
              set(saved) == {f"trial{i}" for i in range(healthy)} and
              all(words[0] == 38002 for words in saved.values()), f"Check {name}.log")
    print("PASS 32 simultaneous counters and isolation of 31 runaway guests", flush=True)
    cmd = guest(args, root / "commands.wasm", probe, "-DCOMMANDS")
    for variant in ("writer", "readonly"):
        profile = root / variant
        manifest(profile, wasm(profile, "probe", cmd, allow_reward=variant == "writer"))
    log = invoke(root, [test, "--gtest_filter=NativePluginIntegration.DeferredRewards"],
                 dict(env, DC2_TEST_NATIVE_PLUGINS=str(root)), "rewards.log")
    check("[  PASSED  ] 1 test" in log, log[-600:])
    counts = json.loads((root / "writer" / STATE).read_text())["probe"]
    check(counts[1] == 2 and counts[3] == 2 and counts[4] == 1 and counts[5] == 1 and counts[6] == 64, str(counts))
    print("PASS permission checks, deferred rewards, queue overflow, cancellation, full bag", flush=True)
    perf = root / "perf"
    manifest(perf, wasm(perf, "counter", bench), install(perf, dll))
    timings = {"baseline": [], "counter": []}

    def measure(log, lab=False):
        samples = re.findall(r"plugins: (baseline|counter) events=(\d+) total_ns=(\d+) peak_ns=(\d+)", log)
        check(len(samples) == 2 and samples[0][1] == samples[1][1], "Event counts differ or missing")
        for name, count, elapsed, peak in samples:
            check(int(count) > 2 if lab else int(count) == 38002, "No gameplay events")
            timings[name].append(round(int(elapsed)/int(count), 2))

    for i in range(5):
        measure(run(perf, "bench"+str(i)))
    print("Synthetic ns/event", timings, flush=True)
    report = {"synthetic_ns_per_event": timings, "medians": {k: statistics.median(v) for k,v in timings.items()}}
    if args.data:
        timings = {"baseline": [], "counter": []}
        def run_lab(lab):
            (lab / "config.json").write_text(json.dumps({"game":{"autosave":False}, "video":{"interpolation":False}}))
            (lab / "idle.input").write_text("0\n")
            log = invoke(lab, [build / "darkchronicle-raster-build.exe", "--headless", "--frames", "600",
                             "--input", lab/"idle.input", "--window", "640x360", "--invincible",
                             "--run-dir", lab, "--save", lab/"saves", "--data", args.data.resolve(),
                             "--fast-load", "--skip-events", "--jump", "dungeon:0:3", "--seed", "1234"],
                         dict(env, DC2_DUNGEON_LAB="1", DC2_LAB_LOADOUT="progressive-v2",
                              DC2_LAB_RECORD=str(lab/"actions.dcl"), DC2_NATIVE_60="1"), "lab.log", 240)
            check("lab ready stage=0" in log and (lab / "actions.dcl").stat().st_size > 64,
                  "Dungeon Lab did not reach field control")
            return log

        for i in range(3):
            lab = root / ("lab"+str(i))
            manifest(lab, wasm(lab, "counter", bench), install(lab, dll), wasm(lab, "observer", good))
            log = run_lab(lab)
            measure(log, True)
            state = json.loads((lab / STATE).read_text())
            check(state["observer"][6] and state["observer"][7], str(state))
            print("Lab", i, state["observer"], flush=True)
        report["lab_ns_per_event"] = timings
        print("Dungeon Lab ns/event", timings)
        heatmap = guest(args, root / "campaign.wasm", FIX / "wasm_campaign.c")
        lab = root / "full-lab"
        settings = [dict(setting, key="rounds", default=12), dict(key="hits", label="Hits", type="bool",
                    default=True), dict(key="filter", label="Filter", type="int", min=0, max=2, default=0)]
        manifest(lab, *(wasm(lab, f"map{i}", heatmap, settings=settings) for i in range(32)))
        log = run_lab(lab)
        rows = re.findall(r"plugins: map\d+ events=(\d+) total_ns=(\d+)", log)
        state = json.loads((lab / STATE).read_text())
        check(len(rows) == len(state) == 32 and len({n for n, _ in rows}) == 1 and
              all(words[0] == int(rows[0][0])-2 > 0 and words[4] == 1 for words in state.values()),
              "Full Lab lost callbacks or persisted state")
        report["full_lab"] = dict(plugins=len(rows), events_each=int(rows[0][0]),
                                  total_ns=sum(int(t) for _, t in rows))
        print("PASS full Lab", report["full_lab"], flush=True)

        def setup(profile):
            manifest(profile, wasm(profile, "trail", example, settings=[setting]), install(profile, dll))

        menu = ["down"] * 6 + ["cross"] + ["down"] * 4 + ["cross"]
        for safe in (False, True):
            folder = home(build, args.data.resolve(), menu, "safe" if safe else "plugins",
                          safe_mode=safe, phase="r13", size="1280x720", plugin_fixture=setup)
            log = (folder / "run.log").read_text(errors="replace")
            check(("plugins: trail   Wasm" in log) == (not safe) and
                  ("plugins: baseline   Active" in log) == (not safe), "Unexpected safe mode activation")
        edit = ["down"] * 6 + ["cross"] + ["down"] * 5 + ["cross", "cross", "right", "down", "down", "cross"]
        settings = home(build, args.data.resolve(), edit, "settings", phase="r13", plugin_fixture=setup)
        prefs = json.loads((settings / "georamod.json").read_text())
        check(prefs["plugins"]["trail"]["interval"] == 4, "Home did not save the Wasm setting")
        wait = [""] * 45
        actions = (dev.ENABLE + dev.TRACE + dev.TIMING + dev.LAB + dev.RECORD + wait +
                   dev.DOWN + dev.OK * 3 + wait + dev.DOWN * 5 + dev.OK + ["up"] + dev.OK + dev.DOWN + dev.OK)
        replay = home(build, args.data.resolve(), actions, "replay", phase="r13", plugin_fixture=setup)
        log = (replay / "run.log").read_text(errors="replace")
        check("developer: Replay complete   /   300 ticks" in log, "Replay failed")
        exported = json.loads(next((replay / "Developer/Reports").glob("*.json")).read_text())
        plugins = exported["plugins"]
        check([p["runtime"] for p in plugins] == ["wasm", "native"] and
              plugins[0]["events"] == plugins[1]["events"] > 0 and all(p["total_ns"] > 0 for p in plugins),
              "Developer profile missing plugin timings")
        check((replay / "saves/saves/test.bin").read_bytes() == b"archive exactly as written", "Save changed")
        report["replay"] = plugins
        print("PASS Home, safe mode, settings, 300-tick replay and profiling", flush=True)
    (root / "results.json").write_text(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
