"""Run the Windows-native effect modules against a synthetic Luau host. Requires the Luau CLI."""
import argparse
import csv
import re
import subprocess
import tempfile
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LUA = ROOT / "game/src/luau"
HOST = Path(__file__).with_name("effect_timing_host.luau")


def bundle(finish):
    lines = HOST.read_text(encoding="utf-8-sig").splitlines()
    lines.insert(0, "local finishOnly = " + str(finish).lower())
    paths = {}
    starts = {}
    for lib in ["vm", "effect/timing", "effect/particles", "effect/motion"]:
        lines.append(f'libs["@lib/{lib}"]=(function()')
        starts[len(lines)] = "lib/" + lib
        lines.extend((LUA / f"lib/{lib}.luau").read_text(encoding="utf8").splitlines())
        lines.append("end)()")
    for file in sorted(LUA.rglob("*.luau")):
        name = file.relative_to(LUA).with_suffix("").as_posix()
        if not re.match(r"^(dungeon/(eff_script|articles|sphida)/|event/tbox/[^/]+/)", name):
            continue
        if finish and not re.search(r"function script.on_finish\(\)\s*\n\s*(?!end\b)\w", file.read_text(encoding="utf8")):
            continue
        lines.append(f'run("{name}", function()')
        starts[len(lines)] = name
        paths[name] = file.read_text(encoding="utf8")
        lines.extend(paths[name].splitlines())
        lines.append("end)")
    return "\n".join(lines), starts, paths


def probe(cli, finish):
    code, starts, paths = bundle(finish)
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "probe.luau"
        path.write_text(code, encoding="utf8")
        result = subprocess.run([cli, str(path)], capture_output=True, timeout=90, encoding="utf8")
        if result.returncode:
            raise RuntimeError(result.stderr[:1000])
    runs = {}
    for row in result.stdout.splitlines():
        tag, *v = row.split("\t")
        if tag == "S":
            name, scenario, dt, status, frame = v
            current = {}
            runs[name, int(scenario), float(dt)] = status, float(frame), current
        elif tag == "W":
            api, line = v[0].split("@")
            index = int(line)
            offset = max(k for k in starts if k < index)
            current[api, starts[offset], index-offset] = tuple(map(float, v[1:]))
    assert len(runs) == (4 if finish else 6) * len(paths)
    return paths, runs



def save(folder, name, rows):
    with (folder / name).open("w", newline="", encoding="utf8") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def family(api):
    if "collision" in api or "damage" in api:
        return "combat"
    if api.startswith(("create_", "play_", "get_random", "set_script", "set_effect_value")):
        return "event"
    if api.startswith("is_"):
        return "poll"
    if api in {"set_sprite_position", "offset_sprite_position", "set_sprite_rotation",
               "offset_sprite_rotation", "set_effect_character_position", "set_character_copy_position",
               "rotate_effect_character_toward", "set_effect_character_scale", "set_sprite_scale",
               "spread_sprite_positions", "spread_sprite_scales", "spread_sprite_rotations",
               "set_sprite_color", "offset_sprite_color", "set_sprite_size"}:
        return "transform"
    return "state"


def report(paths, runs, folder, finish):
    modes = range(2 if finish else 3)
    prefix = "finish-" if finish else "timing-"
    folder.mkdir(exist_ok=True, parents=True)
    summary, sites = [], []
    empty = (0, 0, 0, -1, -1, -1)
    for name, text in paths.items():
        if any(runs[name, m, s][0] not in ("cap", "end") for s in (1, .5) for m in modes):
            raise ValueError(name)
        def refs(pattern):
            return " ".join(str(i) for i, line in enumerate(text.splitlines(), 1)
                            if re.search(pattern, line.partition("--")[0]))
        info = dict(module=name, field=refs(r"vm\.wait\(nil, true\)"), step=refs(r"vm\.step_fraction\("),
                    wait1=refs(r"timing\.wait_frames\(1\)"), waits=refs(r"timing\.wait_frames\("),
                    motion=refs(r"motion\.wait_until_finished\("), floor=refs(r"math\.floor\(frame\)"))
        for mode in modes:
            a, ta, old = runs[name, mode, 1]
            b, tb, new = runs[name, mode, .5]
            flags = set()
            if (a, ta) != (b, tb):
                flags.add("duration")
            if "cap" in (a,b):
                flags.add("cap")
            for api, source, line in sorted(old.keys() | new.keys()):
                key = api, source, line
                n0, t0, c0, f0, l0, g0 = old.get(key, empty)
                n, t, c, f, l, g = new.get(key, empty)
                kind = family(api)
                if kind == "transform" and t >= 3:
                    flags.add("field_write" if g == .5 else "sparse_write")
                if kind in ("event", "combat") and n != n0:
                    flags.add(kind + "_count")
                sites.append(dict(module=name, mode=mode, source=source, line=line, api=api, kind=kind,
                                  calls30=int(n0), calls60=int(n), steps30=int(t0), steps60=int(t),
                                  changed30=int(c0), changed60=int(c), first30=f0,last30=l0,first60=f,last60=l,
                                  min_gap60=g if t>1 else ""))
            info[f"result{mode}"] = f"{a} {ta:g} / {b} {tb:g}"
            info[f"flags{mode}"] = " ".join(sorted(flags))
        summary.append(info)
    save(folder, prefix+"modules.csv", summary)
    save(folder, prefix+"sites.csv", sites)
    print(Counter(setflag for row in summary for setflag in set((row["flags0"]+" "+row["flags1"]+" "+row.get("flags2","")).split())))

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli")
    parser.add_argument("--out", type=Path, default=ROOT / "docs/effects")
    args = parser.parse_args()
    for finish in (True, False):
        paths, runs = probe(args.cli, finish)
        print(Counter(x[0] for x in runs.values()).most_common(8))
        report(paths, runs, args.out, finish)
