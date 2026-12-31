"""Compile converted game content into a catalogued Windows-native datapack."""
import argparse
import hashlib
import json
import os
import posixpath
import re
import sqlite3
import tempfile
import zipfile
from contextlib import closing
from pathlib import Path

CATALOG = "chronicle.assets.json"
VERSION = 1


def check(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encode(obj):
    return json.dumps(obj, sort_keys=True, separators=(",", ":")).encode()


def safe(path):
    check(isinstance(path, str) and path and path.lower() not in
          {CATALOG, "chronicle.mod.json", "mods.json", "datapacks.json"}, f"reserved path {path}")
    for part in path.split("/"):
        check(part and not part.endswith((" ", ".")) and not re.search(r'[\x00-\x1f\\:*?"<>|]', part)
              and not re.fullmatch(r"(?i)(con|prn|aux|nul|com\d|lpt\d)(\..*)?", part),
              f"unsafe asset path {path}")
    return path


def declared(project):
    check(project["schema_version"] == VERSION and isinstance(project["assets"], list)
          and project["assets"], "expected a nonempty version 1 project")
    rows = {}
    for item in project["assets"]:
        key = item["id"]
        check(re.fullmatch("[a-z][a-z0-9._-]{0,127}", key) and key not in rows, f"invalid or duplicate ID {key}")
        kind = item["kind"]
        check(kind in ("npc", "texture", "data", "model") and
              (key != "npc.expedition.coordinator" or kind == "npc"), f"invalid kind for {key}")
        deps = item.get("dependencies", [])
        check(isinstance(deps, list) and all(isinstance(x, str) for x in deps), f"bad dependencies for {key}")
        rows[key] = dict(id=key, kind=kind, path=safe(item["path"]), dependencies=set(deps))
    return rows


def discover(root, project, excluded):
    rows = declared(project)
    paths = {}
    sources = {}

    def read(path):
        source = (root / safe(path)).resolve()
        check(source.is_relative_to(root) and source not in excluded and source.is_file(),
              f"missing or unsafe dependency {path}")
        sources[path] = source
        return source

    for key, row in rows.items():
        path = row["path"]
        check(path.casefold() not in paths, f"duplicate path {path}")
        paths[path.casefold()] = key
        read(path)

    for key, row in list(rows.items()):
        if row["kind"] not in ("model", "npc"):
            continue
        path = row["path"]
        check(path.endswith(".gltf"), f"{key} requires converted .gltf")
        model = json.loads(sources[path].read_bytes())
        check(model["asset"]["version"] == "2.0" and model.get("meshes"), f"invalid model {path}")

        def link(name, role, kind="data"):
            source = read(name)
            child = paths.get(name.casefold())
            if child is None:
                child = key + "." + role
                check(len(child) <= 128 and child not in rows, f"generated ID collision {child}")
                rows[child] = dict(id=child, kind=kind, path=name, dependencies=set())
                paths[name.casefold()] = child
            check(rows[child]["path"] == name, f"inconsistent path case {name}")
            row["dependencies"].add(child)
            return source

        for group in ("buffers", "images"):
            for i, entry in enumerate(model.get(group, [])):
                uri = entry.get("uri")
                if uri is None and group == "images" and "bufferView" in entry:
                    continue
                check(uri and not uri.startswith("/") and not re.search(r"[:\\%?#]", uri),
                      f"expected local file URI in {path}: {str(uri)[:80]}")
                name = posixpath.normpath(posixpath.join(posixpath.dirname(path), uri))
                file = link(name, f"{group}.{i}", "texture" if group == "images" else "data")
                if group == "buffers":
                    check(file.stat().st_size >= entry["byteLength"] > 0, f"short buffer {name}")
        if row["kind"] == "npc":
            game = json.loads(link(path[:-5] + ".game.json", "game").read_bytes())
            profile = json.loads(link("gameplay/" + path[:-5] + ".character.json", "profile").read_bytes())
            check(game["schema_version"] == 1 and game["models"] and profile["schema_version"] == 1
                  and profile["kind"] == "character_gameplay" and "info" in profile["profiles"],
                  f"invalid character metadata for {key}")
            for i, image in enumerate(game.get("images", [])):
                if "png" in image:
                    link(image["png"], f"png.{i}", "texture")
    return rows, sources


def compile_pack(project, output):
    project = project.resolve()
    output = output.absolute()
    check(output.suffix.lower() == ".zip" and not output.is_symlink(), "expected an output ZIP")
    db = output.with_suffix(".assets.sqlite3")
    check(not db.is_symlink() and project not in (output.resolve(), db.resolve()), "invalid output")
    rows, sources = discover(project.parent, json.loads(project.read_bytes()), {output.resolve(), db.resolve()})
    import graphlib
    for key, row in rows.items():
        for dep in row["dependencies"]:
            check(dep in rows, f"{key} requires missing ID {dep}")
        row["dependencies"] = sorted(row["dependencies"])
    order = list(graphlib.TopologicalSorter({k: rows[k]["dependencies"] for k in sorted(rows)}).static_order())
    manifest = encode(dict(schema_version=VERSION, assets=[rows[k] for k in order]))
    check(len(manifest) <= 4 * 1024 * 1024, "catalog exceeds 4 MiB")
    output.parent.mkdir(parents=True, exist_ok=True)
    with closing(sqlite3.connect(db)) as con, con:
        con.execute("BEGIN IMMEDIATE")
        con.execute("CREATE TABLE IF NOT EXISTS assets(id TEXT PRIMARY KEY, path TEXT, kind TEXT,"
                    " fingerprint TEXT, payload BLOB)")
        con.execute("CREATE TABLE IF NOT EXISTS edges(asset TEXT, dependency TEXT, PRIMARY KEY(asset,dependency))")
        con.execute("CREATE TABLE IF NOT EXISTS archive(hash TEXT)")
        old = dict(con.execute("SELECT id,fingerprint FROM assets"))
        built = []
        hashes = {}
        for key in order:
            row = rows[key]
            data = sources[row["path"]].read_bytes()
            fingerprint = digest(encode([VERSION, row, digest(data), [hashes[d] for d in row["dependencies"]]]))
            hashes[key] = fingerprint
            if old.get(key) == fingerprint:
                continue
            built.append(key)
            con.execute("INSERT OR REPLACE INTO assets VALUES(?,?,?,?,?)",
                        (key, row["path"], row["kind"], fingerprint, data))
            con.execute("DELETE FROM edges WHERE asset=?", (key,))
            con.executemany("INSERT INTO edges VALUES(?,?)", [(key, d) for d in row["dependencies"]])
        removed = sorted(old.keys() - rows.keys())
        for key in removed:
            con.execute("DELETE FROM assets WHERE id=?", (key,))
            con.execute("DELETE FROM edges WHERE asset=?", (key,))
        prior = con.execute("SELECT hash FROM archive").fetchone()
        publish = bool(built or removed or not prior or not output.exists() or prior[0] != file_hash(output))
        if publish:
            with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as f:
                temp = Path(f.name)
            try:
                with zipfile.ZipFile(temp, "w") as pack:
                    pack.writestr(zipfile.ZipInfo(CATALOG), manifest)
                    for path, payload in con.execute("SELECT path,payload FROM assets ORDER BY path"):
                        pack.writestr(zipfile.ZipInfo(path), payload)
                con.execute("DELETE FROM archive")
                con.execute("INSERT INTO archive VALUES(?)", (file_hash(temp),))
                os.replace(temp, output)
            finally:
                temp.unlink(missing_ok=True)
    return dict(built=built, reused=len(rows)-len(built), removed=removed, published=publish)


def file_hash(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(compile_pack(args.project, args.output)))
    except (OSError, ValueError, KeyError, TypeError, sqlite3.Error) as exc:
        parser.error(str(exc))
