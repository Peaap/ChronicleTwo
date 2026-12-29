"""Fast script probes and optional inventory / native tests, without booting the game."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import subprocess
import time

import test_native60_cinematics as cinema
import test_native60_dungeon as dungeon
import test_native60_combat as combat
import test_native60_effects as effects
import test_native60_transforms as transforms

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "game/src"
LUA = SRC / "luau"
FILTER = "*Timing.*:GameplayTiming*.*:LuauRuntime.*:LuauBytecode.*:EventVector*.*:SceneSequence*.*:PlatformClock.*:MenuChapter.*"


def read(name):
    return (LUA / (name + ".luau")).read_text(encoding="utf-8-sig")


def probes():
    chunks = ["""local dt, shots, skipping = 1, 0, false
local vmhost = {step_fraction=function()return dt end, skipping=function()return skipping end,
                gun_timing=function()return 3,5 end}
local action = {get_equipped_item=function()return 1 end, fire_shot=function()shots+=1 end}
local event = {}\nlocal libs={}
local function require(k) return assert(libs[k], k) end"""]
    for name in ("lib/vm", "lib/timing", "lib/action/timing", "lib/event/wait", "lib/event/object", "lib/event/camera", "lib/event/sound"):
        chunks.append('libs["@' + name + '"]=(function()\n' + read(name) + '\nend)()')
    # Isolate the two real voice waits without importing the complete map runtime.
    message = read("lib/event/message")
    chunks.append('local vm = require("@lib/vm") local message = {}')
    for method in ("wait_voice", "wait_voice_stopping"):
        start = message.index("function message." + method + "(")
        chunks.append(message[start:message.index("\nend\n", start) + 4])
    chunks.append((Path(__file__).with_name("native60_probe.luau")).read_text(encoding="utf8"))
    return "\n".join(chunks)


def inventory(files):
    rows = {}
    for name, body in files.items():
        code = re.sub(r"--[^\n]*", "", body)
        calls = re.findall(r"\bvm\.wait\(([^)]*)\)", code)
        deps = sorted(set(re.findall(r'(?:require|vm\.module)\("@([^"]+)"', code)))
        fields = sum("true" in c for c in calls)
        rows[name] = dict(ordinary=len(calls)-fields, field=fields + code.count("vm.wait_field("),
                          fractional=code.count("vm.step_fraction("), imports=deps,
                          missing=[k for k in deps if k not in files])
    return rows


def scripts(args):
    command = (["wsl.exe", "-e"] if args.wsl else []) + [args.luau]
    if args.wsl and args.luau == "luau":
        command = ["wsl.exe", "-e", "sh", "-c",
                   'cli="$HOME/ct-pre/cache/luau-0.740/luau"; if test -x "$cli"; then exec "$cli"; else exec luau; fi']
    lines = []
    if args.all or args.inventory:
        files = {p.relative_to(LUA).with_suffix("").as_posix(): p.read_text(encoding="utf-8-sig")
                 for p in sorted(LUA.rglob("*.luau"))}
        rows = inventory(files)
        if args.inventory:
            for name, info in effects.inventory().items():
                rows[name]["effect"] = info
            args.inventory.write_text(json.dumps(rows, indent=2), encoding="utf8")
        missing = {name: r["missing"] for name, r in rows.items() if r["missing"]}
        if missing:
            raise SystemExit(f"Missing imports: {missing}")
        print(f"{len(rows)} modules, all literal imports resolved", flush=True)
        if args.all:
            for name, body in files.items():
                if name.startswith("api/"):
                    continue
                lines.append('local f,e=loadstring(' + json.dumps(body, ensure_ascii=False)
                             + ');print(if f then "OK" else ' + json.dumps(name) + '..tostring(e))')
    count = len(lines)
    cases = [("clock", probes()), ("dungeon", dungeon.probes()), ("transforms", transforms.probes()),
             ("combat", combat.probes()), ("effects", effects.probes(args.all)), *cinema.probes()]
    for name, chunk in cases:
        lines.append('assert(loadstring(' + json.dumps(chunk, ensure_ascii=False) + ', "@' + name
                     + '"))();print("PASS ' + name + '")')
    proc = subprocess.run(command, input=("\n".join(lines)+"\n").encode(),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
    output = proc.stdout.decode(errors="replace").splitlines()
    expected = Counter(["PASS " + name for name, _ in cases])
    expected["OK"] = count
    bad = [line for line in output if line not in expected]
    if proc.returncode or bad or Counter(output) != expected:
        raise SystemExit(f"Luau checks failed ({output.count('OK')}/{count})\n" + "\n".join(bad[:20]))
    print(f"{len(cases)} probe groups passed, {count} additional modules compiled", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wsl", action="store_true")
    parser.add_argument("--luau", default=os.environ.get("LUAU_CLI", "luau"))
    parser.add_argument("--all", action="store_true", help="compile the entire script corpus")
    parser.add_argument("--inventory", type=Path, help="write a JSON timing inventory")
    parser.add_argument("--native", type=Path, help="also run the Windows GoogleTest executable")
    parser.add_argument("--filter", default=FILTER)
    args = parser.parse_args()
    start = time.perf_counter()
    scripts(args)
    print(f"Script checks {time.perf_counter()-start:.3f}s", flush=True)
    if args.native:
        exe = args.native.resolve()
        result = subprocess.run([exe, "--gtest_brief=1", "--gtest_filter="+args.filter],
                                cwd=exe.parent, env=dict(os.environ, DC2_GAME_SRC=str(SRC), DC2_NATIVE_60="1"),
                                timeout=180)
        print(f"Total {time.perf_counter()-start:.3f}s")
        raise SystemExit(result.returncode)


if __name__ == "__main__":
    main()
