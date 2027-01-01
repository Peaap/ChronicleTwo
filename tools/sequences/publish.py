"""Publish generated sequences and prune only obsolete, unchanged outputs."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys


def publish(tool, source, build):
    directory = build / "scripts"
    manifest = build / "sequence-files.json"
    old = json.loads(manifest.read_text()) if manifest.exists() else {}
    subprocess.run([tool, source, directory], check=True)
    entries = {}
    for path in sorted(source.rglob("*.flow")):
        relative = path.relative_to(source).with_suffix(".seq").as_posix()
        output = directory / relative
        entries[relative] = hashlib.sha256(output.read_bytes()).hexdigest()
    for relative in old.keys() - entries.keys():
        output = directory / relative
        if (output.suffix == ".seq" and output.resolve().is_relative_to(directory.resolve())
                and output.is_file() and hashlib.sha256(output.read_bytes()).hexdigest() == old[relative]):
            output.unlink()
    temporary = manifest.with_suffix(".tmp")
    temporary.write_text(json.dumps(entries, indent=2) + "\n")
    temporary.replace(manifest)


if __name__ == "__main__":
    publish(*map(Path, sys.argv[1:]))
