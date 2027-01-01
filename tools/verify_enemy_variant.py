"""Exercise a data-only enemy variant on the native Windows replay fixture."""
import argparse
import json
import os
import re
import tempfile
import zipfile
from pathlib import Path

from backend_replay import capture, digest


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def verify(exe, archive, out):
    out.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="enemy-", dir=out))
    print(root, flush=True)
    require(archive.is_file() and archive.suffix.lower() == ".zip", "Supply converted data.zip")
    # A disposable directory on the same volume. Never write through the link.
    link = root / "data.zip"
    (root / "data.json").write_bytes(archive.with_suffix(".json").read_bytes())
    os.link(archive, link)
    try:
        packs = root / "GeoraMod"
        packs.mkdir()
        config = packs / "mods.json"
        spec = Path(__file__).resolve().parents[1] / "docs/port/examples/dockyard/chronicle.gameplay.json"
        manifest = json.loads(spec.read_bytes())
        original = digest(exe.read_bytes())
        results = {}

        def run(label, enabled=True):
            config.write_text(json.dumps(dict(schema_version=1, load_order=["dockyard"] if enabled else [])))
            if enabled:
                with zipfile.ZipFile(packs / "dockyard.zip", "w") as pack:
                    pack.writestr("chronicle.gameplay.json", json.dumps(manifest))
            folder = root / label
            capture(exe, "combat", root / "data", folder, "verify", 1234, None, False)
            require(json.loads((folder / "run.json").read_bytes())["executable"] == original, "binary changed")
            text = (folder / "run.log").read_text(encoding="utf8", errors="replace")
            variants = re.findall(r"^variant .*", text, re.M)
            hp = {}
            for line in text.splitlines():
                if line.startswith("ai "):
                    fields = line.split()
                    if fields[4] == "188":
                        hp.setdefault(int(fields[2]), int(fields[9]))
            results[label] = dict(hp=hp, variants=variants)
            print(label, hp, variants[:1], flush=True)
            require(hp, "no Corsair AI samples")
            return text, hp, variants

        _, base, lines = run("baseline", False)
        require(not lines and set(base.values()) == {230}, "unexpected baseline")
        for label, health in [("added", 300), ("edited", 387)]:
            manifest["enemies"][0]["stats"]["hp"] = health
            if label == "edited":
                manifest["enemies"][0]["behavior"] = {"steps": [
                    {"motion": "strafe_left", "ticks": 4, "speed": 3},
                    {"motion": "native", "ticks": 6}]}
            text, observed, lines = run(label)
            steps = re.findall(r"^behavior id=dockyard\.captain base=188 step=(\d+)", text, re.M)
            require(set(steps) == ({"0", "1"} if label == "edited" else set()), "ordinary floor steering")
            require(lines and all("id=dockyard.captain base=188" in line and
                                  f"hp={health} attack=42 defense=32 abs=60 gilda=35 name=Corsair Captain" in line
                                  for line in lines), "variant stats incorrect")
            require(set(observed.values()) == {230, health}, "expected variant and untouched sibling")
        text, observed, lines = run("disabled", False)
        require(observed == base and not lines and "behavior id=" not in text, "mod state leaked after removal")
        manifest["enemies"][0] = dict(id="dockyard.guard", extends="dockyard.captain")
        text, observed, lines = run("cycle")
        require("inheritance cycle" in text and observed == base and not lines, "invalid graph reached simulation")
        (root / "report.json").write_text(json.dumps(dict(executable=original, runs=results), indent=2))
    finally:
        link.unlink()


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("exe", type=Path)
    cli.add_argument("--data-zip", required=True, type=Path)
    cli.add_argument("--out", required=True, type=Path)
    args = cli.parse_args()
    verify(args.exe.resolve(), args.data_zip.resolve(), args.out.resolve())
