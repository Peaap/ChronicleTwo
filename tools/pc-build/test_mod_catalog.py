"""Replay the GeoraMod browser against a local HTTP feed or the real public endpoint."""
import argparse
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
import zipfile
from test_profile_home import check, run


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    parser.add_argument("--public", action="store_true")
    args = parser.parse_args()
    build = args.build.resolve()
    base = args.data.resolve()
    with tempfile.TemporaryDirectory(dir=build) as local:
        root = Path(local)
        data = root / "data.zip"
        os.link(base, data)
        shutil.copyfile(base.with_suffix(".json"), data.with_suffix(".json"))
        packs = root / "GeoraMod"
        packs.mkdir()
        config = packs / "mods.json"
        initial = b'{"schema_version":1,"load_order":[],"future":42}'
        config.write_bytes(initial)
        if args.public:
            replay(build, data, packs, config, initial, "", None)
            return
        public = root / "public"
        subprocess.run([sys.executable, "-B", Path(__file__).resolve().parents[1] / "georamod/catalog.py",
                        "--database", root / "catalog.sqlite", "--output", public], check=True)
        with ThreadingHTTPServer(("127.0.0.1", 0), partial(SimpleHTTPRequestHandler, directory=str(public))) as http:
            thread = threading.Thread(target=http.serve_forever, daemon=True)
            thread.start()
            try:
                replay(build, data, packs, config, initial, f"http://127.0.0.1:{http.server_port}/", public)
            finally:
                http.shutdown()
                thread.join()


def replay(build, data, packs, config, initial, url, public):
    pause = [""] * (12 if public else 60)
    enter = ["down"]*5 + ["cross"] + [""]*6
    gallery = enter + ["l1"] + pause
    confirm = gallery + ["cross", "cross"] + pause

    def play(name, actions, safe=False):
        root = run(build, data, actions, name, phase="catalog", size="1280x720", safe_mode=safe, catalog=url)
        text = (root / "run.log").read_text(errors="replace")
        print([s for s in text.splitlines() if s.startswith(("catalog:", "mods:"))], flush=True)
        check((root / "saves/saves/test.bin").read_bytes() == b"archive exactly as written", "Changed saves")
        check(json.loads((root / "balance.json").read_text()) == {"preset":"Enhanced","future":19}, "Changed settings")
        return text

    if public:
        doc = json.loads((public / "index.json").read_text())
        first = doc["packages"][0]
        archive = public / (first["sha256"]+".zip")
        original = archive.read_bytes()
        archive.write_bytes(bytes(len(original)))
        check("SHA-256" in play("corrupt", confirm), "Failed to reject corrupt download")
        archive.write_bytes(original)
        bad = io.BytesIO()
        with zipfile.ZipFile(bad,"w") as z:
            z.writestr("unexpected.dll", b"test")
        digest = hashlib.sha256(bad.getvalue()).hexdigest()
        (public / (digest+".zip")).write_bytes(bad.getvalue())
        index = public / "index.json"
        pristine = index.read_bytes()
        first.update(sha256=digest, size=len(bad.getvalue()))
        index.write_text(json.dumps(doc))
        check("Unsupported file" in play("unsupported",confirm), "Unexpected archive accepted")
        index.write_bytes(pristine)
        play("cancel",gallery+["cross","circle"])
        play("safe",confirm,True)
        check(not list(packs.glob("*.zip")) and config.read_bytes()==initial, "Invalid mod installed")
        check(not list(packs.parent.glob(".gm-stage-*")), "Staging directory leaked")
    else:
        check("listings (network)" in play("gallery",gallery), "No public response")
        play("offer",gallery+["cross"])
    mouse = gallery + ["select", "mouse:-110,-16", "mouse1", "mouse:65,60", "mouse1"] + pause
    log = play("installed", mouse if public else confirm)
    check("listings (network)" in log and "installed disabled" in log, "No confirmed download")
    installed, = packs.glob("*.zip")
    with zipfile.ZipFile(installed) as archive:
        meta = json.loads(archive.read("chronicle.gameplay.json"))["metadata"]
    check(installed.stem=="gm-"+meta["id"] and config.read_bytes()==initial, "Install changed order")
    previous = installed.read_bytes()
    log = play("enable",enter+["square","start"]+[""]*18+["down","down","cross"])
    check("saved 1 packs" in log and json.loads(config.read_text()) ==
          {"schema_version":1,"load_order":[installed.stem],"future":42}, "Review or save failed")
    log = play("restart", gallery)
    check("enabled=1 disabled=0" in log and installed.read_bytes()==previous, "Installed package changed")
    if public:
        # With only the installed package in the feed there must be nothing to install.
        index.write_text(json.dumps({"schema_version":1,"packages":[json.loads(pristine)["packages"][0]]}))
        log = play("duplicate",gallery+["select","cross","cross"]+pause)
        check("installed disabled" not in log and installed.read_bytes()==previous and
              len(list(packs.glob("*.zip")))==1, "Installed package duplicated or overwritten")
    if meta["id"] == "peaap.double-catch":
        check("effective FP=200%" in log, "Mounted pack did not change the active fishing multiplier")
    print("PASS browser installation, explicit activation and restart",flush=True)


if __name__ == "__main__":
    main()
