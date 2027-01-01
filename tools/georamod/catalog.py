"""Build the GeoraMod catalog database and a self-contained, read-only HTTP feed."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import sqlite3
import zipfile
from contextlib import closing

MAX_ZIP = 32 << 20
MAX_INDEX = 1 << 20
SCHEMA = """
CREATE TABLE IF NOT EXISTS packages (
  id TEXT PRIMARY KEY, version TEXT NOT NULL, metadata TEXT NOT NULL,
  published INTEGER NOT NULL, sha256 TEXT NOT NULL, size INTEGER NOT NULL
);
"""


def build(source, database, output):
    if not source.is_dir():
        raise ValueError("Missing catalog source")
    output.mkdir(parents=True, exist_ok=True)
    database.parent.mkdir(parents=True, exist_ok=True)
    if database.resolve().is_relative_to(output.resolve()):
        raise ValueError("Keep the database outside the public folder")
    previous = output / "index.json"
    dates = {row["sha256"]: row["published"] for row in json.loads(previous.read_bytes())["packages"]} if previous.exists() else {}
    with closing(sqlite3.connect(database)) as db, db:
        db.execute(SCHEMA)
        db.execute("DELETE FROM packages")
        for folder in sorted(source.iterdir()):
            if not folder.is_dir():
                continue
            manifest = folder / "chronicle.gameplay.json"
            doc = json.loads(manifest.read_bytes())
            meta = doc["metadata"]
            if not re.fullmatch(r"[a-z0-9][a-z0-9._-]{0,63}", meta["id"]) or ".." in meta["id"]:
                raise ValueError(f"Invalid ID in {folder}")
            if doc["schema_version"] != 1 or "party" in doc:
                raise ValueError(f"Unsupported manifest in {folder}")
            buf = io.BytesIO()
            modified = 0
            with zipfile.ZipFile(buf, "w", zipfile.ZIP_STORED) as archive:
                for file in sorted(folder.rglob("*")):
                    if file.is_dir():
                        continue
                    name = file.relative_to(folder).as_posix()
                    if file.is_symlink() or not (name in ("chronicle.gameplay.json", "preview.png")
                            or (name.startswith("textures/") and name.endswith(".png"))
                            or (name.startswith("audio/") and name.endswith(".wav"))):
                        raise ValueError(f"Unsupported file {file}")
                    if file.stat().st_size + buf.tell() > MAX_ZIP:
                        raise ValueError("Package too large")
                    modified = max(modified, int(file.stat().st_mtime))
                    archive.writestr(zipfile.ZipInfo(name), file.read_bytes())
                if len(archive.infolist()) > 512:
                    raise ValueError("Too many files")
            payload = buf.getvalue()
            if len(payload) > MAX_ZIP or manifest.stat().st_size > MAX_INDEX:
                raise ValueError("Package or manifest too large")
            digest = hashlib.sha256(payload).hexdigest()
            modified = dates.get(digest, modified)
            db.execute("INSERT INTO packages VALUES (?,?,?,?,?,?)",
                       (meta["id"], meta["version"], json.dumps(meta), modified, digest, len(payload)))
            target = output / (digest + ".zip")
            tmp = target.with_suffix(".tmp")
            tmp.write_bytes(payload)
            tmp.replace(target)
        rows = db.execute("SELECT metadata,published,sha256,size FROM packages ORDER BY published DESC,id")
        entries = [dict(metadata=json.loads(meta), published=stamp, sha256=digest, size=size)
                   for meta, stamp, digest, size in rows]
        data = json.dumps(dict(schema_version=1, packages=entries), indent=2).encode()
        if len(data) > MAX_INDEX or len(entries) > 500:
            raise ValueError("Catalog exceeds client limits")
        tmp = output / "index.tmp"
        tmp.write_bytes(data)
        tmp.replace(output / "index.json")
    print(f"Exported {len(entries)} packages to {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    root = Path(__file__).resolve().parent
    parser.add_argument("--source", type=Path, default=root/"mods" if (root/"mods").is_dir() else root.parents[1]/"game/catalog-mods")
    parser.add_argument("--database", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    build(args.source, args.database, args.output)
