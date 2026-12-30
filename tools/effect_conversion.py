"""Build a local, reviewable intermediate representation. No imported pixels or binaries."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
from zipfile import ZipFile

AUDIT = Path(__file__).resolve().parents[1] / "docs/effects"


def records(name):
    with (AUDIT / (name + ".csv")).open(encoding="utf-8-sig", newline="") as source:
        return list(csv.DictReader(source))


def digest(data):
    return hashlib.sha256(data).hexdigest()


def convert(archive):
    packs = {r["path"]: r for r in records("packs")}
    emitters, templates, scripts = [], {}, []
    for record in records("emitters"):
        path = record["path"]
        raw = archive.read(path)
        if digest(raw) != packs[path]["sha256"]:
            raise ValueError(f"Changed emitter pack {path}. Refresh the effects audit before converting.")
        commands = [(tag, args.strip()) for tag, args in re.findall(
            r"(?m)^\s*([A-Z0-9_]+)\b([^;]*);", raw.decode("cp932"))]
        ordinal = int(record["ordinal"])
        start = [i for i, (tag, _) in enumerate(commands) if tag == "EFFECT_START"][ordinal]
        end = next(i for i in range(start+1, len(commands)) if commands[i][0] == "EFFECT_END")
        body = commands[start+1:end]
        key = digest(json.dumps(body).encode())
        if key != record["body_hash"]:
            raise ValueError(f"Unverified emitter {path} {ordinal}")
        review = record["review"].split()
        emitters.append(dict(pack=path, sha256=digest(raw), ordinal=ordinal, name=record["name"],
                             attachment="host", clock="authored_frames", texture=record["texture"],
                             documents=record["texture_docs"].split(), review=review,
                             route="manual" if review else "template", body=key,
                             controller=[c for c in commands if c[0] in ("BUFFER_SIZE", "WAIT_FRAME")]))
        if not review:
            params = {}
            for tag, text in body:
                args = next(csv.reader([text], skipinitialspace=True))
                params[tag] = [value if tag == "TEX_NAME" else float(value) for value in args]
            templates[key] = dict(renderer="sprite", parameters=params, depth_test="gequal",
                                  depth_write=False, clock="authored_frames")
    for item in records("scripts"):
        owners = [k for k in ("gameplay", "audio", "child", "command", "rng", "external") if item[k] == "1"]
        scripts.append(dict(module=item["module"], sha256=item["sha256"], host=owners,
                            route="sprite_review" if item["visual"] == "sprite" and not owners else "native"))
    return dict(version=1, runtime="native", emitters=emitters, templates=templates, scripts=scripts)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, default=Path(os.getenv("LOCALAPPDATA", ".")) / "chronicletwo/data.zip")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    with ZipFile(args.data) as archive:
        result = convert(archive)
    args.out.write_text(json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False), encoding="utf-8")
    print("occurrences", len(result["emitters"]), "candidates",
          sum(e["route"] == "template" for e in result["emitters"]),
          "unique templates", len(result["templates"]), "scripts", len(result["scripts"]))
