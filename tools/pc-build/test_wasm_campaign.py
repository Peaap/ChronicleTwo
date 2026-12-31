"""Seeded gameplay property tests and load measurements with a known guest."""
import argparse
import json
import os
from pathlib import Path
import random
import tempfile

from test_wasm import FIX, REPO, STATE, check, guest, invoke, manifest, wasm


def workload(path, module, seed, count, width, rounds, modes, limit=False):
    rng = random.Random(seed)
    entries, prefs, states = [], {}, {}
    choices = ["All", "Items", "Late"]
    schema = [
        dict(key="rounds", label="Samples", type="int", min=1, max=160, default=1),
        dict(key="hits", label="Count hits", type="bool", default=False),
        dict(key="filter", label="Filter", type="choice", choices=choices, default="All")]
    for i in range(count):
        name = f"campaign{i}"
        entries.append(wasm(path, name, module[i % len(module)], settings=schema))
        samples = 160 if limit and i == 0 else rng.randint(max(1, rounds//2), rounds)
        prefs[name] = dict(rounds=samples, hits=bool(rng.getrandbits(1)), filter=rng.choice(choices))
        states[name] = [rng.getrandbits(32) for _ in range(8)]
    manifest(path, *entries)
    spec = dict(seed=seed, count=count, width=width, rounds=rounds, modes=modes, limit=int(limit))
    expected = {k: [v["rounds"], int(v["hits"]), choices.index(v["filter"])] for k,v in prefs.items()}
    (path / "workload.json").write_text(json.dumps(dict(spec, expected=expected)))
    (path / STATE).write_text(json.dumps(states))
    (path / "georamod.json").write_text(json.dumps(dict(schema_version=1, plugins=prefs)))
    return spec


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build", type=Path, default=REPO.parent / "windows-native-build/R13-stage")
    ap.add_argument("--distro", default="Ubuntu-24.04")
    ap.add_argument("--clang", default="clang")
    ap.add_argument("--seed", type=int, default=1307)
    args = ap.parse_args()
    build = args.build.resolve()
    root = Path(tempfile.mkdtemp(prefix="campaign-", dir=build))
    print(root, flush=True)
    env = {k:v for k,v in os.environ.items() if not k.startswith(("DC2_", "KZ_"))}
    for key in ("APPDATA", "LOCALAPPDATA", "TEMP", "TMP"):
        (root / key).mkdir()
        env[key] = str(root / key)
    env.update(DC2_GAME_SRC=str(REPO / "game/src"), SDL_AUDIO_DRIVER="dummy")
    module = [guest(args, root / f"campaign{i}.wasm", FIX / "wasm_campaign.c", *flags)
              for i, flags in enumerate([[], ["-O1"], ["-Os"], ["-O2", "-x", "c++", "-std=c++17"]])]
    results = {}
    # Fixed boundary cases, then randomized valid profiles. Changing the seed
    # regenerates settings, state, event order, attributes and batch sizes.
    runs = [("solo", 1, 48, 128, 60), ("squad", 8, 24, 40, 60),
            ("capacity", 32, 12, 20, 60), ("isolation", 32, 20, 3, 1)]
    rng = random.Random(args.seed)
    for n in range(12):
        runs.append((f"mix{n}", rng.randint(2, 32), rng.randint(1, 14), rng.randint(1, 14), 10))
    for i, (name, count, width, rounds, modes) in enumerate(runs):
        path = root / name
        spec = workload(path, module, (args.seed + i) % 2**32, count, width, rounds, modes, name=="isolation")
        log = invoke(path, [build / "darkchronicle_tests.exe", "--gtest_filter=NativeGame.WasmCampaign"],
                     dict(env, DC2_WASM_CAMPAIGN=str(path)), "campaign.log", 120)
        check("[  PASSED  ] 1 test" in log, log[-500:])
        timing = json.loads((path / "timing.json").read_text())
        results[name] = dict(**spec, **timing)
        print(name, timing, flush=True)
    (root / "results.json").write_text(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
