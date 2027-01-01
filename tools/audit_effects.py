"""Static VFX census. Run from the checkout using Python 3.10+ with an imported data.zip."""
import argparse
import ast
import csv
import hashlib
import json
import os
import re
from collections import Counter, defaultdict
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "game/src"
FLOW = SRC / "sequences"


def read(path):
    return path.read_text(encoding="utf-8-sig")


def save(folder, name, rows):
    with (folder / (name + ".csv")).open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def scan_pack(archive, folder):
    tags = read(SRC / "script/effect.cpp").split("effm_tag[", 1)[1].split("};", 1)[0]
    known = set(re.findall(r'\{"(\w+)"', tags))
    packs, blocks, hits = [], [], []
    counts = Counter()
    names = set()
    with ZipFile(archive) as z:
        for entry in sorted(z.infolist(), key=lambda e: e.header_offset):
            path = entry.filename
            names.add(path.lower())
            if path.lower().endswith(".json"):
                raw = z.read(entry)
                counts["json"] += 1
                if re.search(rb'EFFECT_START|ALPHA_TYPE', raw, re.I):
                    hits.append(path)
                continue
            if not path.lower().endswith((".em", ".eff")):
                continue
            data = z.read(entry)
            text = data.decode("cp932")
            pattern = r'(?m)^\s*([A-Z0-9_]+)\b([^;]*);'
            commands = [(k, v.strip()) for k, v in re.findall(pattern, text)]
            unknown = sorted(set(k for k, v in commands) - known)
            image = next((v.strip('"') for k, v in commands if k == "IMG_NAME"), "")
            starts = [i for i, (k, _) in enumerate(commands) if k == "EFFECT_START"]
            incomplete = bool(re.sub(pattern, "", text).strip())
            packs.append(dict(path=path, sha256=digest(data), image=image, blocks=len(starts),
                              unknown=" ".join(unknown), residue=int(incomplete)))
            for i in starts:
                end = next(j for j in range(i+1, len(commands)) if commands[j][0] == "EFFECT_END")
                body = commands[i+1:end]
                params = dict(body)
                counts.update(k for k, v in body)
                review = {k for k, v in body if re.search(r'_MUL|MOVE_|SCALE_TYPE|_P\d_RAND|GRAVITY|ALPHA_BLEND', k)}
                if not body:
                    review.add("empty")
                for k, v in body:
                    if k.endswith("_RAND") and v.split(",")[0].strip() == "2":
                        review.add("averaged_rng")
                if unknown or incomplete or len(params) != len(body):
                    review.add("syntax")
                blocks.append(dict(path=path, ordinal=starts.index(i), name=commands[i][1].strip('"'),
                                   texture=params.get("TEX_NAME", "").strip('"'), image=image,
                                   body_hash=digest(json.dumps(body).encode()), review=" ".join(sorted(review)),
                                   tags=" ".join(params)))
        members = {n.lower(): n for n in z.namelist()}
        for b in blocks:
            index = b["path"].lower().rsplit("/", 1)[0] + "/pack.json"
            b["texture_docs"] = ""
            if index in members:
                docs = json.loads(z.read(members[index])).get("texture_members", [])
                for doc in docs:
                    key = doc["path"].lower()
                    if key in members:
                        textures = json.loads(z.read(members[key])).get("entries", [])
                        if any(t.get("name") == b["texture"] for t in textures):
                            b["texture_docs"] += doc["path"] + " "
            b["texture_docs"] = b["texture_docs"].strip()
            if b["texture"] and not b["texture_docs"]:
                b["review"] = (b["review"] + " texture_lookup").strip()
        models = []
        for key in sorted(members):
            if key.startswith("dungeon/eff_script/") and key.endswith(".gltf"):
                model = json.loads(z.read(members[key]))
                models.append(dict(path=members[key], meshes=len(model.get("meshes", [])),
                                   animations=len(model.get("animations", [])), skins=len(model.get("skins", [])),
                                   images=len(model.get("images", [])), materials=len(model.get("materials", []))))
        save(folder, "models", models)
    save(folder, "packs", packs)
    save(folder, "emitters", blocks)
    return names, dict(json_files=counts.pop("json"), json_tag_hits=hits, recognized_tags=len(known),
                       files=len(packs), distinct_files=len({p["sha256"] for p in packs}),
                       models=len(models), animated=sum(bool(m["animations"]) for m in models),
                       skinned=sum(bool(m["skins"]) for m in models),
                       resolved_textures=sum(bool(b["texture_docs"]) for b in blocks),
                       blocks=len(blocks), distinct_bodies=len({b["body_hash"] for b in blocks}),
                       simple=sum(not b["review"] for b in blocks),
                       simple_bodies=len({b["body_hash"] for b in blocks if not b["review"]}), tags=counts)


def registry(names, modules, folder):
    src = read(SRC / "script/effscript.cpp").split("eff_spt_base_def[", 1)[1].split("};", 1)[0]
    rows, ids = [], defaultdict(list)
    pattern = r'\{\s*((?:"[^"]*"\s*)+),\s*EFF_SPT_BASE_(CHR|IMG),\s*"([^"]*)",\s*"([^"]*)"'
    for i, (label, kind, asset, script) in enumerate(re.findall(pattern, src)):
        name = b"".join(ast.literal_eval('b"' + part + '"') for part in re.findall('"([^"]*)"', label))
        resource = ("dungeon/eff_script/" + asset + ".gltf" if kind == "CHR"
                    else "textures/dungeon/eff_script/" + asset + ".json") if asset else ""
        key = "dungeon/eff_script/" + script.lower() + ".stb"
        module = key[:-4] if key[:-4] in modules else ""
        if module:
            ids[module].append(str(i))
        rows.append(dict(base=i, name=name.decode("cp932", errors="replace"), kind=kind,
                         resource=resource, in_zip=int(resource.lower() in names), key=key, module=module))
    assert len(rows) == src.count("EFF_SPT_BASE_CHR") + src.count("EFF_SPT_BASE_IMG")
    save(folder, "registry", rows)
    return ids, dict(types=Counter(r["kind"] for r in rows), modules=len(ids),
                     missing_module=sum(not r["module"] for r in rows),
                     no_asset=sum(not r["resource"] for r in rows),
                     zip_matches=sum(r["in_zip"] for r in rows))


FLAGS = dict(sprite=r"sprite", model=r"effect_character|character_copy",
             gameplay=r"collision_primitive|damage_object", audio=r"sound",
             child=r"^create_effect_[12]$", command=r"call_command", rng=r"random",
             external=r"owner|scene_character|target|entry_object|event_object|intersection|script_value|work_vector")


def scripts(ids, folder):
    rows, callers, api = [], [], Counter()
    for path in sorted(FLOW.rglob("*.flow")):
        module = path.relative_to(FLOW).with_suffix("").as_posix()
        text = re.sub(r"//[^\n]*", "", read(path))
        calls = set(re.findall(r"\beffect\.(\w+)\s*\(", text))
        spawn = Counter(re.findall(r"\b(\w+\.\w*effect\w*)\s*\(", text, re.I))
        for fn, n in sorted(spawn.items()):
            if "sound_effect" not in fn.lower():
                callers.append(dict(module=module, function=fn, occurrences=n))
        if not re.match(r"^(dungeon/(eff_script|articles|sphida)/|event/tbox/[^/]+/)", module):
            continue
        flags = {k: int(any(re.search(p, c) for c in calls)) for k, p in FLAGS.items()}
        helpers = sorted(set(re.findall(r'@lib/effect/(\w+)', text)))
        if "particles" in helpers:
            flags["sprite"] = flags["rng"] = 1
        api.update(calls)
        kind = ["indirect", "sprite", "model", "mixed"][flags["sprite"] + 2 * flags["model"]]
        rows.append(dict(module=module, sha256=digest(path.read_bytes()), key=module + ".stb", bases=" ".join(ids.get(module, [])),
                         visual=kind, **flags, helpers=" ".join(helpers), calls=" ".join(sorted(calls))))
    save(folder, "scripts", rows)
    save(folder, "sequence-sites", callers)
    return dict(total=len(rows), distinct_files=len({r["sha256"] for r in rows}), unregistered=sum(not r["bases"] for r in rows),
                calls=api,
                flags={k: sum(r[k] for r in rows) for k in FLAGS},
                visual_by_gameplay=Counter(r["visual"] + str(r["gameplay"]) for r in rows),
                sprite_review=[r["module"] for r in rows if r["visual"] == "sprite"
                               and not any(r[k] for k in ("gameplay", "audio", "child", "command"))])


def native(folder):
    sites, methods, families = [], [], []
    tokens = re.compile(r"\b(?:\w*(?:Effect|EffSpt|EffScript|Particle|AfterImage|LensFlare|DepthOfField)\w*|"
                        r"mgC3DSprite|CPSetSprite|mgTransWorldPrim3DSprite|DivSpriteScreen|mgCSprite)\b", re.I)
    for path in sorted(SRC.rglob("*.cpp")):
        if "tests" in path.parts:
            continue
        rel = path.relative_to(ROOT).as_posix()
        lines = read(path).splitlines()
        groups = {
            "primitive": r"\b(?:CPreSprite|mgCDrawPrim|mgPortDraw2D|mgC3DSprite|mgCSprite)\b",
            "environment": r"rain(?:drop)?\b|snow|smoke|ripple|splash|geyser|dust|water|mist|fog",
            "battle": r"spark|flash|aura|magic|glow|beam|lightning|explos|tornado|fire|afterimage|trail",
            "screen": r"lensflare|depthoffield|raster|fade|blur|snapshotframe|copytexture|blittexture",
            "effect": tokens.pattern,
        }
        code = "\n".join(line.partition("//")[0] for line in lines)
        hits = {k: len(re.findall(v, code, re.I)) for k, v in groups.items()}
        if any(hits.values()):
            families.append(dict(file=rel, **hits))
        for n, line in enumerate(lines, 1):
            line = line.partition("//")[0]
            for token in sorted(set(tokens.findall(line))):
                sites.append(dict(file=rel, line=n, token=token))
            if re.search("effect|effscript|editeff|water|editexception|mg_sprite", path.stem):
                for owner, fn in re.findall(r"^.*?\b(\w+)::(~?\w+)\([^;]*\)\s*(?:const\s*)?\{", line):
                    methods.append(dict(file=rel, line=n, owner=owner, method=fn))
    save(folder, "native-scope", families)
    save(folder, "native-sites", sites)
    save(folder, "native-methods", methods)
    return dict(scope_files=len(families), files=len({s["file"] for s in sites}), hits=len(sites), method_candidates=len(methods))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, default=Path(os.getenv("LOCALAPPDATA", ".")) / "chronicletwo/data.zip")
    parser.add_argument("--out", type=Path, default=ROOT / "docs/effects")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    modules = {p.relative_to(FLOW).with_suffix("").as_posix() for p in FLOW.rglob("*.flow")}
    names, packs = scan_pack(args.data, args.out)
    ids, bases = registry(names, modules, args.out)
    result = dict(packs=packs, registry=bases, scripts=scripts(ids, args.out), native=native(args.out))
    (args.out / "summary.json").write_text(json.dumps(result, sort_keys=True, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    main()
