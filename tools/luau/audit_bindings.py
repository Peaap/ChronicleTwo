"""Audit numeric Luau calls against current C++ registrations and typed signatures.

Use --json for every call site. Exit nonzero if a generic call needs review.
A retail annotation alone cannot suppress an accepted output command.
"""

from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path
import re

from stb import catalog, sources


ROOT = Path(__file__).resolve().parents[2]
MODULES = ROOT / "game/src/luau"
CALL = re.compile(r"\b(\w+)\.call_command\s*\(")
NON_CODE = re.compile(
    r"(?:--)?\[(=*)\[.*?\]\1\]|--[^\n]*|"
    r'''"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\x60(?:\\.|[^\x60\\])*\x60''',
    re.S,
)


def calls():
    for path in sorted(MODULES.rglob("*.luau")):
        text = path.read_text(encoding="utf-8-sig")
        if "call_command" not in text:
            continue
        # Preserve offsets for multiline calls, and leave a placeholder for string arguments.
        code = NON_CODE.sub(lambda m: (" " if m[0].startswith("--") else "s") + " " * (len(m[0]) - 1), text)
        for match in CALL.finditer(code):
            args, end = sources._call_args(code, match.end() - 1)
            if args and not args[-1]:
                args.pop()
            number = int(args[0]) if args and args[0].isdecimal() else None
            tail = text[end:].partition("\n")[0].strip()
            yield {
                "file": path.relative_to(MODULES).as_posix(),
                "line": text.count("\n", 0, match.start()) + 1,
                "kind": match[1],
                "id": number,
                "argc": len(args) - 1,
                "retail": tail.removeprefix("-- retail: ") if tail.startswith("-- retail: ") else "",
            }


def audit():
    kinds = json.loads((ROOT / "tools/luau/commands.json").read_text(encoding="utf-8"))["kinds"]
    registered = {}
    for kind in sources.KIND_SOURCES:
        source, entries, table, handlers = sources.load(ROOT, kind)
        numbers = {e.name: e.value for e in entries}
        commands = {c["no"]: c for c in kinds[source.namespace]["commands"]}
        for name, enum in table:
            number = numbers[enum]
            registered[source.namespace, number] = (handlers.get(name), commands.get(number), source.source)

    for site in calls():
        key = site["kind"], site["id"]
        argc = site["argc"]
        handler, command, file = registered.get(key, (None, None, None))
        if handler:
            site["handler"] = handler.name
            site["source"] = f"{file}:{handler.line}"
        signature = None
        if command:
            signature = next((s for s in command["signatures"] if s["argc"] == argc), None)
            if signature:
                site["params"] = [f"{p['dir']} {p['type']}" for p in signature["params"]]
        status = "review"
        if site["id"] is None:
            status = "dynamic-id"
        elif key not in registered:
            status = "unregistered"
        elif not handler or not command or command["handler"] != handler.name:
            status = "catalog-mismatch"
        # _GET_EVENT_DATA switches on the field. Its nested argc switch
        # covers rotation only and cannot reject a 5-slot map transform.
        elif handler.name != "_GET_EVENT_DATA" and catalog._accepts(handler, argc) is False:
            status = "rejected-arity"
        elif signature and any(p["dir"] == "out" for p in signature["params"]):
            status = "discarded-output"
        site["status"] = status
        site["expected"] = (
            status == "unregistered" and site["retail"] == f"command {site['id']} is not registered"
            or status == "rejected-arity" and site["retail"] == f"the handler rejects {argc} arguments"
        )
        yield site


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true", help="Print detailed JSON to stdout")
    args = parser.parse_args()
    sites = list(audit())
    issues = [site for site in sites if not site["expected"]]
    summary = {
        "calls": len(sites),
        "distinct_commands": len({(s["kind"], s["id"]) for s in sites}),
        "by_status": dict(Counter(s["status"] for s in sites)),
        "needs_review": len(issues),
    }
    if args.json:
        print(json.dumps({"summary": summary, "sites": sites}, indent=2))
    else:
        print(json.dumps(summary))
        for site in issues:
            print(f"{site['file']}:{site['line']} {site['kind']} {site['id']} argc={site['argc']} {site['status']}")
    return int(bool(issues))


if __name__ == "__main__":
    raise SystemExit(main())
