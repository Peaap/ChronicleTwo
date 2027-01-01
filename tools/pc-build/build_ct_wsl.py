"""Copy changed working files to a dedicated Linux mirror, then cross-build Windows-native."""
import json
import hashlib
import msvcrt
import shutil
import subprocess
import sys
import time
import tempfile
from pathlib import Path

scripts = Path(__file__).resolve().parent
source = scripts.parents[1]
root = source.parent
out = root / "windows-native-build"
out.mkdir(exist_ok=True)
wsl = ["wsl.exe", "-d", "Ubuntu-24.04", "--exec"]
linux_home = subprocess.check_output(wsl + ["printenv", "HOME"], text=True).strip()
live_log = Path(r"\\wsl.localhost\Ubuntu-24.04") / linux_home.lstrip("/") / "ct-pre" / "build.log"

def show_build_log():
    viewer = ["tail", "-n", "20", "-F", f"{linux_home}/ct-pre/build.log"]
    if subprocess.run(wsl + ["pgrep", "-fx", " ".join(viewer)], stdout=subprocess.DEVNULL).returncode == 0:
        return
    if shutil.which("wt.exe"):
        subprocess.Popen(["wt.exe", "new-tab", "--title", "ChronicleTwo Windows-native live build", *wsl, *viewer])
    else:
        subprocess.Popen(wsl + viewer, creationflags=subprocess.CREATE_NEW_CONSOLE)

def log_status(message):
    print(message, flush=True)
    with live_log.open("a", encoding="utf-8") as stream:
        print(message, file=stream)

def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()

def stage():
    # One metadata scan on ext4, one on NTFS. Only changed bytes cross the VM boundary.
    # Keep the normal source mirror, sync manifest and build lock for isolated test builds.
    out = stage_dir
    start = time.perf_counter()
    manifest = out / 'staged.json'
    old = json.loads(manifest.read_text()) if manifest.exists() else {}
    scan = ('set -e; cd ~/ct-pre/build; '
            'for exe in darkchronicle_tests.exe dc2data.exe dc2data_bridge_test.exe; do if test -f "$exe"; then find "$exe" -printf "%C@ %s %p\\0"; fi; done; '
            'if test -d fixtures; then find fixtures -type f -name "*.mp4" -printf "%C@ %s %p\\0"; fi; '
            'find darkchronicle-raster-build.exe ffmpeg.exe *.dll *LICENSE*.txt *.license.txt '
            'assets fonts glyphs notifications scripts ui -type f -printf "%C@ %s %p\\0"')
    entries = subprocess.check_output(wsl + ['bash','-c',scan]).decode().split('\0')
    current = {}
    # The shared Ninja tree also contains test binaries from isolated runs.
    # A game-only build must neither publish nor prune a separate test build.
    stage_tests = validation or "darkchronicle_tests" in sys.argv or "all" in sys.argv
    test_exe = "darkchronicle_tests.exe"
    if not stage_tests and test_exe in old:
        current[test_exe] = old[test_exe]
    pending = {}
    for entry in entries:
        if not entry:
            continue
        stamp, size, name = entry.split(' ', 2)
        if name.lower() == "luau-license.txt" or (name.startswith("scripts/") and not name.endswith(".seq")):
            continue
        if name == test_exe and not stage_tests:
            continue
        if name == "dc2data_bridge_test.exe" and not validation:
            continue
        path = out / name
        if Path(name).anchor or '..' in Path(name).parts:
            raise ValueError(name)
        previous = old.get(name)
        try:
            stat = path.stat()
        except FileNotFoundError:
            stat = None
        if previous and stat and previous[:2] == [stamp, stat.st_mtime_ns] and stat.st_size == int(size):
            current[name] = previous
        else:
            pending[name] = stamp
    changed = []
    # The PE linker emits a new build ID on each link. Copy it directly.
    executable = 'darkchronicle-raster-build.exe'
    candidates = pending.keys() - {executable}
    if candidates:
        names = b''.join(name.encode()+b'\0' for name in candidates)
        hashes = subprocess.check_output(wsl + ['bash','-c',
            'cd ~/ct-pre/build && xargs -0 sha256sum -z --'], input=names)
        for line in hashes.decode().split('\0'):
            if not line:
                continue
            checksum, name = line.split('  ', 1)
            dest = out / name
            if dest.is_file() and digest(dest) == checksum:
                current[name] = [pending[name],dest.stat().st_mtime_ns,checksum]
            else:
                changed.append(name)
    copied = 0
    if changed:
        # Extract on NTFS before replacing any live files. A failed transfer is retryable.
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            listing = Path(tmp) / 'files.list'
            listing.write_bytes(b''.join(name.encode()+b'\0' for name in changed))
            if len(changed) <= 16:
                command = 'dest=$PWD; cd ~/ct-pre/build && xargs -0 -a "$dest/files.list" cp --parents -t "$dest" --'
                subprocess.run(wsl + ['bash','-c',command],cwd=tmp,check=True)
            else:
                command = 'tar -b 2048 -C ~/ct-pre/build -cf payload.tar --null -T files.list'
                subprocess.run(wsl + ['bash','-c',command],cwd=tmp,check=True)
                subprocess.run(['tar.exe','-xf','payload.tar'],cwd=tmp,check=True)
            for name in changed:
                staged, dest = Path(tmp) / name, out / name
                if not dest.resolve().is_relative_to(out):
                    raise ValueError(name)
                checksum = digest(staged)
                dest.parent.mkdir(parents=True,exist_ok=True)
                staged.replace(dest)
                copied += 1
                current[name] = [pending[name], dest.stat().st_mtime_ns, checksum]
    if executable in pending:
        dest = out / executable
        temp = out / 'incoming-game.tmp'
        subprocess.run(wsl + ['bash','-ec',
            'cp ~/ct-pre/build/darkchronicle-raster-build.exe incoming-game.tmp'],cwd=out,check=True)
        temp.replace(dest)
        current[executable] = [pending[executable],dest.stat().st_mtime_ns,None]
        copied += 1
    for name in old.keys() - current.keys():
        dest = out / name
        if dest.resolve().is_relative_to(out) and dest.is_file() and digest(dest) == old[name][2]:
            dest.unlink()
    if old != current:
        temp = manifest.with_suffix('.tmp')
        temp.write_text(json.dumps(current))
        temp.replace(manifest)
    log_status(f"Stage {time.perf_counter()-start:.3f}s, {copied} files replaced")

def sync():
    manifest = out / "source.json"
    old = json.loads(manifest.read_text()) if manifest.exists() else {}
    current = {}
    for prefix in ("", "tools/kazarov/"):
        files = subprocess.check_output(["git", "ls-files", "-z", "--cached", "--others",
                                         "--exclude-standard"], cwd=source / prefix)
        for name in files.decode().split("\0"):
            if not name or name == "tools/kazarov":
                continue
            key = prefix + name
            try:
                stat = (source / key).stat()
            except FileNotFoundError:
                continue
            current[key] = [stat.st_mtime_ns, stat.st_size]
    # Mirror only the two Windows icon inputs from this ignored directory.
    for name in ("launcher.ico", "launcher-128.rgba"):
        key = "game/assets/icon/local/" + name
        if (source / key).is_file():
            stat = (source / key).stat()
            current[key] = [stat.st_mtime_ns, stat.st_size]
    for name in ("cdiscord.h", "discord_partner_sdk.dll", "License-Notices.txt"):
        key = "game/local-discord/" + name
        if (source / key).is_file():
            stat = (source / key).stat()
            current[key] = [stat.st_mtime_ns, stat.st_size]
    changed = [k for k in current if current[k] != old.get(k)]
    removed = old.keys() - current.keys()
    listing = out / "changes.txt"
    listing.write_bytes(b"".join(k.encode()+b"\0" for k in changed))
    log_status(f"Syncing {len(changed)} changed and {len(removed)} removed files")
    if removed:
        subprocess.run(wsl + ["bash","-c",'cd ~/ct-pre/src && xargs -0 -r rm -f --'],
                       input=b"".join(k.encode()+b"\0" for k in removed if not Path(k).is_absolute() and ".." not in Path(k).parts), check=True)
    if changed:
        with subprocess.Popen(["tar.exe","-cf","-","--null","-T",str(listing)], cwd=source,
                              stdout=subprocess.PIPE) as tar:
            subprocess.run(wsl + ["bash","-c","mkdir -p ~/ct-pre/src && tar -xf - -C ~/ct-pre/src"],
                           stdin=tar.stdout, check=True)
            if tar.wait():
                raise RuntimeError("Source transfer failed")
    if removed or changed:
        temp = manifest.with_suffix(".tmp")
        temp.write_text(json.dumps(current))
        temp.replace(manifest)

if __name__ == "__main__":
    start = time.perf_counter()
    stage_dir = out
    validation = "--validation" in sys.argv
    if validation:
        sys.argv.remove("--validation")
        sys.argv.extend(["--stage-name", "validation-stage"])
    if "--stage-name" in sys.argv:
        index = sys.argv.index("--stage-name")
        name = sys.argv[index + 1]
        if not name.endswith("-stage") or not name.replace("-", "").isalnum():
            sys.exit("Use a staging name such as R4-stage")
        stage_dir = out / name
        if stage_dir.resolve().parent != out.resolve():
            sys.exit("Staging must stay inside the build directory")
        stage_dir.mkdir(exist_ok=True)
        del sys.argv[index:index + 2]
    if validation and stage_dir.name != "validation-stage":
        sys.exit("Validation requires its own stage")
    if "--wamr" in sys.argv and "--no-wamr" in sys.argv:
        sys.exit("Choose one Wasm configuration")
    with (out / ".kazarov-build.lock").open("a+b") as lock:
        lock.seek(0)
        msvcrt.locking(lock.fileno(),msvcrt.LK_NBLCK,1)
        if "--sync-only" not in sys.argv:
            show_build_log()
        sync()
        print(f"Sync took {time.perf_counter()-start:.2f}s", flush=True)
        if "--sync-only" not in sys.argv:
            result = subprocess.run(wsl + ["bash", "./ct-wsl.sh", *sys.argv[1:]], cwd=scripts)
            if result.returncode:
                log_status(f"Build failed with exit code {result.returncode}")
                sys.exit(result.returncode)
            stage()
            if validation:
                from validate import export_tests
                export_tests(wsl, linux_home, "--rust-tests" in sys.argv)
            log_status(f"Windows-native build complete in {time.perf_counter()-start:.2f}s")
