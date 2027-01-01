"""Map compiled sequences, dependencies and native commands using the offline catalogs."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import struct

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "game/src/sequences"
CATALOG = ROOT / "tools/luau"
IMPORT = re.compile(r'(import|vm\.module)\s*\(\s*"@(lib/[^"]+)"\s*\)')
CALL = re.compile(r'\b(action|monster|effect|event|event_arg|vmhost|cmath)\.(\w+)\s*\(')


def family(path):
    if path.startswith("lib/"):
        return "library"
    if path.startswith(("mainchr/", "dungeon/act_script/")):
        return "action"
    if path.startswith("dungeon/monster/"):
        return "monster"
    if path.startswith(("dungeon/eff_script/", "dungeon/articles/", "dungeon/sphida/")) or (
            path.startswith("event/tbox/") and path.count("/") > 2):
        return "effect"
    if path.startswith("event/") and "_arg" in path.split("/")[-1]:
        return "event_arg"
    if path == "test":
        return "debug"
    return "event"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="staged scripts directory")
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    catalog = json.loads((CATALOG / "commands.json").read_text())["kinds"]
    programs = json.loads((CATALOG / "programs.json").read_text())["kinds"]
    modules = {}
    commands = {}
    for kind, spec in catalog.items():
        for cmd in spec["commands"]:
            if cmd.get("luau"):
                commands[spec["namespace"] + "." + cmd["luau"]] = {
                    "index": cmd["no"], "handler": cmd.get("handler"),
                    "source": cmd.get("source"), "registration": spec["registration"],
                    "forms": len(cmd.get("signatures", []))}
    direct = set(re.findall(r'host\["([\w.]+)"\]', (ROOT / "game/src/luau_runtime.cpp").read_text()))
    errors = []
    if not SOURCE.is_dir():
        parser.error(f"missing sequence sources at {SOURCE}")
    for f in sorted(SOURCE.rglob("*.flow")):
        path = f.relative_to(SOURCE).with_suffix("").as_posix()
        text = f.read_text(encoding="utf-8-sig")
        imports = IMPORT.findall(text)
        # Remove string literals and comments before matching native call sites.
        code = re.sub(r'''"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|/\*[\s\S]*?\*/|//[^\n]*''', "", text)
        names = Counter(space + "." + key for space, key in CALL.findall(code))
        for name in names:
            base = re.sub(r"(?:_(?:int|float))?(?:_\d+v?)?$", "", name)
            if name in direct or name in commands or base in commands or name.endswith(".call_command"):
                continue
            if re.sub(r"_\d+v?$", "", name) not in commands:
                errors.append(f"{path}: unclassified call {name}")
        out = args.directory / (path + ".seq")
        if not out.is_file():
            errors.append(f"{path}: missing sequence")
        else:
            with out.open("rb") as stream:
                if stream.read(4) != struct.pack("<I", 0x01514553):
                    errors.append(f"{path}: invalid sequence version")
        modules[path] = dict(kind=family(path), imports=[n for t, n in imports if t == "import"],
                             lazy=[n for t, n in imports if t == "vm.module"],
                             native_sites=dict(sorted(names.items())),
                             waits=len(re.findall(r"\bvm\.wait\w*\(", code)),
                             skip_sections=len(re.findall(r"\bvm\.(?:section|guard)\(", code)),
                             camera_calls=sum(n for key, n in names.items() if "camera" in key))
    if not modules:
        errors.append("no authored sequences found")
    for path, module in modules.items():
        for dep in module["imports"] + module["lazy"]:
            if dep not in modules:
                errors.append(f"{path}: missing {dep}")
    for out in args.directory.rglob("*"):
        if out.is_file() and (out.suffix != ".seq" or out.relative_to(args.directory).with_suffix("").as_posix() not in modules):
            errors.append(f"unexpected staged file {out}")
    summary = dict(families=dict(Counter(m["kind"] for m in modules.values())),
                   modules=len(modules), bindings=len(commands), supplemental=sorted(direct),
                   imports=sum(len(m["imports"]) for m in modules.values()),
                   lazy=sum(len(m["lazy"]) for m in modules.values()),
                   waits=sum(m["waits"] for m in modules.values()),
                   guarded_regions=sum(m["skip_sections"] for m in modules.values()),
                   camera_calls=sum(m["camera_calls"] for m in modules.values()))
    report = dict(summary=summary, problems=errors, commands=commands, programs=programs, modules=modules)
    args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(summary)
    if errors:
        print(*errors[:10], sep="\n")
        raise SystemExit(f"{len(errors)} errors")


if __name__ == "__main__":
    main()
