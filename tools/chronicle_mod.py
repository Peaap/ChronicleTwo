"""Create and check Chronicle Two API 1 datapacks without launching the game."""
import argparse
import json
from pathlib import Path
import re
import sys
from zipfile import ZipFile, BadZipFile

EVENTS = ("floor_clear", "monster_defeated", "weapon_level", "expedition_collected", "spheda_win")
ABSENT = object()
MANIFEST = "chronicle.mod.json"


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def name(value):
    return isinstance(value, str) and re.fullmatch("[a-z0-9._-]{1,64}", value) is not None


def version(value):
    return type(value) is int and 1 <= value <= 2147483647


def check(spec, loaded):
    require(isinstance(spec, dict) and version(spec.get("api")) and spec["api"] == 1, "unsupported API")
    key = spec.get("id")
    require(name(key) and key not in loaded, "invalid or duplicate module ID")
    require(version(spec.get("version")), "invalid module version")
    require(spec.get("capability") == "event_counter" and name(spec.get("counter")), "invalid counter")
    require(spec.get("event") in EVENTS, "unknown event")
    dependencies = spec.get("requires", {})
    require(isinstance(dependencies, dict), "requires must be an object")
    for dep, minimum in dependencies.items():
        require(version(minimum) and loaded.get(dep, 0) >= minimum, f"unmet dependency {dep}")
    loaded[key] = spec["version"]


def manifest(path):
    if path.is_dir():
        file = path / MANIFEST
        if not file.is_file():
            return ABSENT
        require(file.stat().st_size <= 65536, "oversized manifest")
        return json.loads(file.read_bytes())
    with ZipFile(path) as archive:
        for entry in archive.infolist():
            require(entry.compress_type in (0, 93), f"{entry.filename} needs ZIP Store or Zstandard")
            require(not entry.flag_bits & 0x2041, f"encrypted entry {entry.filename}")
        matches = [f for f in archive.infolist() if f.filename.lower() == MANIFEST]
        if not matches:
            return ABSENT
        require(len(matches) == 1 and matches[0].file_size <= 65536, "duplicate or oversized manifest")
        return json.loads(archive.read(matches[0]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True, dest="command")
    create = commands.add_parser("new")
    create.add_argument("folder", type=Path)
    create.add_argument("id")
    create.add_argument("event", choices=EVENTS)
    verify = commands.add_parser("check")
    verify.add_argument("packs", type=Path, nargs="+", help="directories or ZIP files in configured load order")
    args = parser.parse_args()
    loaded = {}
    if args.command == "new":
        spec = dict(api=1, id=args.id, version=1, requires={}, capability="event_counter",
                    event=args.event, counter="total")
        check(spec, loaded)
        args.folder.mkdir(parents=True, exist_ok=True)
        with (args.folder / MANIFEST).open("x", encoding="utf-8") as out:
            json.dump(spec, out, indent=2)
            out.write("\n")
    else:
        for path in args.packs:
            spec = manifest(path)
            if spec is ABSENT:
                print(path, "asset pack")
                continue
            check(spec, loaded)
            print(path, spec["id"], spec["version"], spec["event"])


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, BadZipFile, RuntimeError, NotImplementedError) as error:
        sys.exit(str(error))
